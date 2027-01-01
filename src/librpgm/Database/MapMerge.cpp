#include "Database/MapMerge.hpp"
#include "Database/MapData.hpp"
#include "Database/MapEventLinks.hpp"
#include "Database/MapMergeBounds.hpp"
#include "Database/MapPlacement.hpp"
#include "Database/MapTransform.hpp"
#include "Database/MergeEventSlots.hpp"
#include "Database/TilePainter.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace rpgm {
namespace {
using Json = MapMerge::Json;
using Source = MapEventLinks::Source;
using RegionReason = MapMerge::RegionReason;
constexpr int MAX_REGION = 255;
constexpr int LAYERS = TilePainter::REGION_LAYER + 1;

struct Encounter {
  const Json* original{};
  // Compare the troop, weight and all plugin fields independently of key order.
  nlohmann::json attributes;
  std::set<int> regions;
  std::vector<int> assigned;
};

struct Input {
  const Json* map{};
  int width{}, height{};
  const MapMerge::Regions* definitions{};
  std::set<int> painted;
  std::set<int> referenced;
  std::vector<Encounter> rules;
};

bool integer(const Json& value, int minimum, int maximum) {
  return value.is_number_integer() && value >= minimum && value <= maximum;
}

const Json& encounters(const Json& map) {
  static const Json empty = Json::array();
  const auto found = map.find("encounterList");
  return found == map.end() ? empty : *found;
}

bool readEncounters(Input& input) {
  for (const auto& row : encounters(*input.map)) {
    if (!row.contains("troopId") || !integer(row.at("troopId"), 1, std::numeric_limits<int>::max()) || !row.contains("weight") || !integer(row.at("weight"), 0, std::numeric_limits<int>::max()) ||
        !row.contains("regionSet") || !row.at("regionSet").is_array()) {
      return false;
    }

    auto& rule = input.rules.emplace_back();
    rule.original = &row;
    rule.attributes = row;
    rule.attributes.erase("regionSet");

    for (const auto& id : row.at("regionSet")) {
      // Preserve plugin IDs supported by the region plane, but only assign
      // new IDs from the editor's native 1–255 palette.

      if (!integer(id, 0, std::numeric_limits<std::uint16_t>::max())) {
        return false;
      }

      rule.regions.insert(id.get<int>());
      input.referenced.insert(id.get<int>());
    }
  }

  return true;
}

bool differentSettings(const Json& base, const Json& candidate) {
  const auto matches = [](const Json& left, const Json& right) {
    return std::ranges::all_of(left.items(), [&](const auto& item) {
      const auto& key = item.key();
      if (key == "width" || key == "height" || key == "data" || key == "events" || key == "encounterList") {
        return true;
      }

      const auto other = right.find(key);
      return other != right.end() && *other == item.value();
    });
  };

  return !matches(base, candidate) || !matches(candidate, base);
}

// A troop with an empty regionSet is global. Determine the effective encounter
// list separately for each painted ID, including maps with no encounters at all.
// Never encode a dropped rule as an empty set: it would become global again.
Json mergeEncounters(std::vector<Input>& inputs, std::vector<Source>& sources, bool gaps, std::vector<MapMerge::RegionIssue>& issues) {
  const auto& first = encounters(*inputs.front().map);

  const bool shared = !gaps && std::ranges::all_of(inputs, [&](const Input& input) {
    // Both engines test region membership. Preserve encounter order, but ignore
    // object key order and the order of IDs within each region set.
    return std::ranges::equal(inputs.front().rules, input.rules, [](const Encounter& left, const Encounter& right) {
      return left.attributes == right.attributes && left.regions == right.regions;
    });
  });

  if (shared && std::ranges::none_of(inputs, &Input::definitions)) {
    return first;
  }

  std::set<int> reserved;
  bool hasZero = false;

  for (const auto& input : inputs) {
    reserved.insert(input.painted.begin(), input.painted.end());
    reserved.insert(input.referenced.begin(), input.referenced.end());
    hasZero |= input.painted.contains(0);
  }

  struct Pool {
    int destination{};
    MapMerge::Region definition;
    std::vector<Encounter*> rules;
  };

  std::map<int, std::vector<Pool>> pools;

  if (gaps && !hasZero) {
    pools[0].emplace_back();
  }

  std::vector<std::pair<int, int>> aliases;
  int freeId = 1;
  const auto assign = [&](Input& input, Source& source, int id) {
    std::vector<Encounter*> rules;

    for (auto& rule : input.rules) {
      if (rule.regions.empty() || rule.regions.contains(id)) {
        rules.push_back(&rule);
      }
    }

    const MapMerge::Region empty;
    const auto& definition = input.definitions && input.definitions->contains(id) ? input.definitions->at(id) : empty;
    auto& options = pools[id];
    const auto matching = std::ranges::find_if(options, [&](const Pool& option) {
      const auto& prior = option.definition;
      const bool namesMatch = prior.name.empty() || definition.name.empty() || prior.name == definition.name;
      const bool colorsMatch = !prior.color || !definition.color || prior.color == definition.color;
      return namesMatch && colorsMatch && std::ranges::equal(option.rules, rules, {}, &Encounter::attributes, &Encounter::attributes);
    });
    int destination = id;

    if (matching != options.end()) {
      destination = matching->destination;
      if (matching->definition.name.empty()) {
        matching->definition.name = definition.name;
      }

      if (!matching->definition.color) {
        matching->definition.color = definition.color;
      }
    } else {
      if (!options.empty()) {
        while (freeId <= MAX_REGION && reserved.contains(freeId)) {
          ++freeId;
        }

        if (id == 0 || freeId > MAX_REGION) {
          issues.push_back({.reason = id == 0 ? RegionReason::UnassignedConflict : RegionReason::Exhausted, .mapId = source.mapId, .original = id});
          return;
        }

        destination = freeId++;
        if (shared) {
          aliases.emplace_back(id, destination);
        }
      }

      for (auto* rule : rules) {
        rule->assigned.push_back(destination);
      }

      options.push_back({.destination = destination, .definition = definition, .rules = std::move(rules)});
    }

    if (destination != id) {
      source.regionIds.emplace(id, destination);
      issues.push_back({.reason = RegionReason::Reassigned, .mapId = source.mapId, .original = id, .destination = destination});
    }
  };

  for (std::size_t index = 0; index < inputs.size(); ++index) {
    for (const int id : inputs.at(index).painted) {
      assign(inputs.at(index), sources.at(index), id);
    }
  }

  // Preserve rules for currently unpainted regions without displacing an ID
  // already used on another map. Reserve every such ID before assigning any.

  for (std::size_t index = 0; index < inputs.size(); ++index) {
    for (const int id : inputs.at(index).referenced) {
      if (!inputs.at(index).painted.contains(id)) {
        assign(inputs.at(index), sources.at(index), id);
      }
    }
  }

  // Keep global rules global and retain the original ordering and plugin data.
  if (shared) {
    auto result = first;
    for (auto& row : result) {
      auto& ids = row.at("regionSet");
      for (const auto& [original, replacement] : aliases) {
        if (std::ranges::contains(ids, Json(original))) {
          ids.push_back(replacement);
        }
      }
    }

    return result;
  }

  if (gaps && hasZero && !pools[0].front().rules.empty()) {
    issues.push_back({.reason = RegionReason::GapEncounters});
  }

  Json result = Json::array();

  for (const auto& input : inputs) {
    for (const auto& rule : input.rules) {
      if (rule.assigned.empty()) {
        continue;
      }

      auto row = *rule.original;
      row.at("regionSet") = rule.assigned;
      result.push_back(std::move(row));
    }
  }

  return result;
}

void copyTiles(const Input& input, const Source& source, Json::array_t& output, int width, int height) {
  const auto& data = input.map->at("data").get_ref<const Json::array_t&>();

  for (std::ptrdiff_t layer = 0; layer < LAYERS; ++layer) {
    for (int row = 0; row < input.height; ++row) {
      const auto inputOffset = ((layer * input.height) + row) * input.width;
      const auto outputOffset = (((layer * height) + source.y + row) * width) + source.x;
      const auto start = output.begin() + outputOffset;
      const auto end = std::copy_n(data.begin() + inputOffset, input.width, start);

      if (layer == TilePainter::REGION_LAYER && !source.regionIds.empty()) {
        for (auto cell = start; cell != end; ++cell) {
          const auto replacement = source.regionIds.find(cell->get<int>());
          if (replacement != source.regionIds.end()) {
            *cell = replacement->second;
          }
        }
      }
    }
  }
}
} // namespace

MapMerge::Result MapMerge::compose(const std::vector<MapPlacement>& placements, int destinationMapId, const Lookup& lookup, int eventLimit, const MapRegions& definitions, const Origins& origins) {
  if (placements.size() < 2) {
    return {.error = Error::TooFewMaps};
  }

  if (destinationMapId <= 0 || std::ranges::any_of(placements, [destinationMapId](const MapPlacement& placement) {
        return placement.mapId == destinationMapId;
      })) {
    return {.error = Error::InvalidDestination};
  }

  MapMergeBounds bounds;
  std::set<int> seen;
  std::vector<Input> inputs;
  std::vector<Source> transformed;
  rpgm::MergeEventSlots slots(eventLimit);
  int covered = 0;
  bool settingsDiffer = false;

  for (const auto& position : placements) {
    if (!seen.insert(position.mapId).second) {
      return {.error = Error::DuplicateMap, .mapId = position.mapId};
    }

    const auto* map = lookup && position.mapId > 0 ? lookup(position.mapId) : nullptr;

    if (map == nullptr || !mapData::validMap(*map)) {
      return {.error = Error::InvalidSource, .mapId = position.mapId};
    }

    if (!inputs.empty()) {
      const auto& base = *inputs.front().map;

      if (base.at("tilesetId") != map->at("tilesetId")) {
        return {.error = Error::DifferentTilesets};
      }

      settingsDiffer = settingsDiffer || differentSettings(base, *map);
    }

    auto& input = inputs.emplace_back();
    input.map = map;
    const auto entries = definitions.find(position.mapId);
    if (entries != definitions.end() && !entries->second.empty()) {
      input.definitions = &entries->second;
      for (const auto& entry : entries->second) {
        input.referenced.insert(entry.first);
      }
    }

    input.width = map->at("width").get<int>();
    input.height = map->at("height").get<int>();
    const auto footprint = MapMergeBounds::from(position, input.width, input.height);
    bounds.include(footprint);
    if (!bounds.fits()) {
      return {.error = Error::OutsideBounds};
    }

    // Fail before loading more maps. Once overlap is excluded, the sum of
    // source areas is bounded by the output and reveals any unfilled space.

    for (std::size_t index = 0; index + 1 < inputs.size(); ++index) {
      const auto& other = placements.at(index);

      const auto& prior = inputs.at(index);
      if (footprint.overlaps(MapMergeBounds::from(other, prior.width, prior.height))) {
        return {.error = Error::Overlap, .mapId = position.mapId, .otherId = other.mapId};
      }
    }

    covered += input.width * input.height;

    if (!readEncounters(input)) {
      return {.error = Error::InvalidEncounters, .mapId = position.mapId};
    }

    const auto& data = map->at("data").get_ref<const Json::array_t&>();

    const std::ptrdiff_t regionOffset = static_cast<std::ptrdiff_t>(TilePainter::REGION_LAYER) * input.width * input.height;
    for (auto it = data.begin() + regionOffset; it != data.end(); ++it) {
      input.painted.insert(it->get<int>());
    }

    if (!slots.reserve(position.eventSlots, *map)) {
      return {.error = Error::InvalidSlot, .mapId = position.mapId};
    }
  }

  // Resolve every ID before translating references, including forward links.
  int highest = 0;
  int eventCount = 0;
  for (std::size_t index = 0; index < inputs.size(); ++index) {
    const auto& position = placements.at(index);
    auto& source = transformed.emplace_back();
    source.mapId = position.mapId;
    source.x = static_cast<int>(position.x - bounds.left);
    source.y = static_cast<int>(position.y - bounds.top);

    const auto record = [&](const MergeEventSlots::Assignment& slot) {
      source.eventIds.emplace(slot.original, slot.destination);
      highest = std::max(highest, slot.destination);
      ++eventCount;
    };

    if (!slots.assignMap(position.eventSlots, *inputs.at(index).map, record)) {
      return {.error = Error::EventLimit};
    }
  }

  if (highest == eventCount) {
    for (auto& source : transformed) {
      source.denseEventCount = eventCount;
    }
  }

  // A source slot identifies an event across siblings of the same split only.
  // Keep the returned per-map slot tables local to each placement.
  std::map<const MapSplitLinks*, MapEventLinks::Rejoin> groups;
  std::vector<const MapEventLinks::Rejoin*> links(inputs.size());
  for (std::size_t index = 0; index < transformed.size(); ++index) {
    const auto& source = transformed.at(index);
    const auto origin = origins.find(source.mapId);
    if (origin == origins.end() || !origin->second) {
      continue;
    }

    auto& group = groups[origin->second.get()];
    group.origin = origin->second.get();
    group.pieces.emplace(source.mapId, index);
    for (const auto& entry : source.eventIds) {
      if (!group.eventIds.insert(entry).second) {
        return {.error = Error::InvalidSlot, .mapId = source.mapId};
      }
    }

    links.at(index) = &group;
  }

  const auto width = static_cast<int>(bounds.width);
  const auto height = static_cast<int>(bounds.height);

  std::vector<EventIssue> eventIssues;
  Json next = Json::object();

  for (const auto& [key, value] : inputs.front().map->items()) {
    if (key == "data" || key == "events" || key == "encounterList") {
      next.emplace(key, nullptr);
    } else {
      next.emplace(key, Json(value));
    }
  }

  next.at("width") = width;
  next.at("height") = height;
  std::vector<RegionIssue> regionIssues;
  auto rules = mergeEncounters(inputs, transformed, covered != width * height, regionIssues);
  if (next.contains("encounterList")) {
    next.at("encounterList") = std::move(rules);
  } else {
    next.emplace("encounterList", std::move(rules));
  }

  Json::array_t tiles(static_cast<std::size_t>(width) * height * LAYERS, 0);
  Json::array_t events(static_cast<std::size_t>(highest) + 1);

  for (std::size_t index = 0; index < inputs.size(); ++index) {
    const auto& input = inputs.at(index);
    const auto& source = transformed.at(index);
    copyTiles(input, source, tiles, width, height);

    for (const auto& original : rpgm::mapData::events(*input.map)) {
      if (original.is_null()) {
        continue;
      }

      const int destination = source.eventIds.at(original.at("id").get<int>());
      auto& event = events.at(static_cast<std::size_t>(destination));
      event = original;
      event.at("x") = original.at("x").get<int>() + source.x;
      event.at("y") = original.at("y").get<int>() + source.y;
      auto issues = MapEventLinks::remap(event, source.mapId, destinationMapId, transformed, {}, &slots, nullptr, links.at(index));
      for (auto& issue : issues) {
        eventIssues.push_back({.mapId = source.mapId, .issue = std::move(issue)});
      }

      event.at("id") = destination;
    }
  }

  next.at("data") = std::move(tiles);
  rpgm::mapData::setEvents(next, std::move(events));

  if (!mapData::validMap(next)) {
    return {.error = Error::InvalidResult};
  }

  return {.map = std::move(next), .sources = std::move(transformed), .settingsDiffer = settingsDiffer, .regionIssues = std::move(regionIssues), .eventIssues = std::move(eventIssues)};
}
} // namespace rpgm
