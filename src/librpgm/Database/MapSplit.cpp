#include "Database/MapSplit.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/EventCommands/SetEventLocation.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/MapData.hpp"
#include "Database/MapEventLinks.hpp"
#include "Database/MapTransform.hpp"
#include "Database/TilePainter.hpp"

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <iterator>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace rpgm {
namespace {
using Json = MapSplit::Json;
constexpr int LAYERS = TilePainter::REGION_LAYER + 1;
// Splitting can multiply large plugin settings and empty event slots by
// the number of pieces. Budget these separately from the actual tile data.
constexpr std::size_t MAX_DUPLICATED_BYTES = std::size_t{64} * 1024 * 1024;

std::size_t storage(const Json& value) {
  std::size_t bytes{};
  std::vector<const Json*> pending{&value};
  while (!pending.empty()) {
    const auto& current = *pending.back();
    pending.pop_back();
    bytes += sizeof(Json);
    if (current.is_string()) {
      bytes += current.get_ref<const std::string&>().size();
    } else if (current.is_structured()) {
      for (auto item = current.begin(); item != current.end(); ++item) {
        if (current.is_object()) {
          bytes += sizeof(std::string) + item.key().size();
        }

        pending.push_back(&*item);
      }
    }
  }

  return bytes;
}

Json crop(const Json& source, const MapSplit::Rect& rect, int width, int height) {
  const auto& data = source.at("data").get_ref<const Json::array_t&>();
  Json::array_t tiles;
  tiles.reserve(static_cast<std::size_t>(rect.width) * rect.height * LAYERS);
  for (int layer = 0; layer < LAYERS; ++layer) {
    for (int row = rect.y; row < rect.y + rect.height; ++row) {
      const auto start = data.begin() + (((static_cast<std::ptrdiff_t>(layer) * height) + row) * width) + rect.x;
      tiles.insert(tiles.end(), start, start + rect.width);
    }
  }

  return tiles;
}

using TileKey = std::tuple<EventCode, int, int>;
using RowChanges = std::map<MapSplitLinks::Command, MapSplitLinks::Command>;

using Detail = std::variant<Direction, TileType>;

struct Destination {
  TileKey tile;
  int operand;
  Detail detail;
};

std::optional<Destination> destination(const Json& row) {
  const auto code = row.find("code");
  const auto args = row.find("parameters");
  if (code == row.end() || !fitsInt(*code) || args == row.end()) {
    return std::nullopt;
  }

  const int id = code->get<int>();
  if (id == magic_enum::enum_integer(EventCode::Set_Event_Location) && validCommandParameters(id, *args)) {
    const SetEventLocationCommand move(std::nullopt, *args);
    if (move.mode == TransferMode::Direct) {
      return Destination{.tile = {move.code(), move.x, move.y}, .operand = move.event, .detail = move.direction};
    }
  } else if (id == magic_enum::enum_integer(EventCode::Get_Location_Info) && validCommandParameters(id, *args)) {
    const GetLocationInfoCommand query(std::nullopt, *args);
    if (query.source == LocationSource::Direct_designation) {
      return Destination{.tile = {query.code(), query.x, query.y}, .operand = query.variable, .detail = query.type};
    }
  }

  return std::nullopt;
}

struct TileRow {
  int operand;
  Detail detail;
  MapSplitLinks::Command position;

  std::strong_ordering operator<=>(const TileRow&) const = default;
};

using Positions = std::map<TileKey, std::vector<TileRow>>;

bool indexDestinations(const Json& pages, int event, Positions& positions) {
  for (std::size_t page = 0; page < pages.size(); ++page) {
    const auto& data = pages.at(page);
    const auto list = data.find("list");
    if (list == data.end() || !list->is_array()) {
      return false;
    }

    for (std::size_t row = 0; row < list->size(); ++row) {
      if (const auto target = destination(list->at(row))) {
        positions[target->tile].push_back({.operand = target->operand, .detail = target->detail, .position = {event, page, row}});
      }
    }
  }

  for (auto& entry : positions) {
    std::ranges::sort(entry.second);
  }

  return true;
}

bool trackDestinations(const Json& before, const Json& after, const MapSplitLinks& origin, int event, RowChanges& changes) {
  const auto& anchors = origin.destinations;
  const auto first = anchors.lower_bound({event, 0, 0});
  if (first == anchors.end() || std::get<0>(first->first) != event) {
    return true;
  }

  Positions original;
  Positions edited;
  if (!indexDestinations(before, event, original) || !indexDestinations(after, event, edited)) {
    return false;
  }

  for (auto entry = first; entry != anchors.end() && std::get<0>(entry->first) == event; ++entry) {
    const auto& [owner, page, step] = entry->first;
    if (page >= before.size()) {
      return false;
    }

    const auto& list = before.at(page).at("list");
    if (step >= list.size()) {
      return false;
    }

    const auto target = destination(list.at(step));
    if (!target) {
      return false;
    }

    const auto found = edited.find(target->tile);
    if (found == edited.end()) {
      return false;
    }

    auto previous = std::ranges::subrange(original.at(target->tile));
    auto candidates = std::ranges::subrange(found->second);
    if (previous.size() != candidates.size()) {
      return false;
    }

    // A split can give local and remote tiles identical coordinates. Use the
    // event or variable first, then facing or query type only to break ties.
    const auto narrow = [&](const auto& value, auto member) {
      if (previous.size() > 1) {
        previous = std::ranges::equal_range(previous, value, {}, member);
        candidates = std::ranges::equal_range(candidates, value, {}, member);
      }

      return previous.size() == candidates.size();
    };

    if (!narrow(target->operand, &TileRow::operand) || !narrow(target->detail, &TileRow::detail)) {
      return false;
    }

    // Identical rows are interchangeable only when every one points to
    // the same remote tile. A local row has no anchor. Check each group once.
    const auto& firstRow = previous.front().position;
    if (firstRow != entry->first) {
      if (!anchors.contains(firstRow)) {
        return false;
      }

      continue;
    }

    const auto& tile = entry->second;
    auto candidate = candidates.begin();
    for (const auto& row : previous) {
      const auto anchor = anchors.find(row.position);
      if (anchor == anchors.end() || anchor->second.mapId != tile.mapId || anchor->second.x != tile.x || anchor->second.y != tile.y) {
        return false;
      }

      if (row.position != candidate->position) {
        changes.emplace(row.position, candidate->position);
      }

      ++candidate;
    }
  }

  return true;
}

bool trackLinks(const Json& before, const Json& after, const MapSplitLinks& origin, RowChanges& changes) {
  const auto same = [](const Json& left, const Json& right, const char* key) {
    const auto original = left.find(key);
    const auto current = right.find(key);
    return original != left.end() && current != right.end() && *original == *current;
  };

  if (!same(before, after, "width") || !same(before, after, "height")) {
    return false;
  }

  const auto& original = mapData::events(before);
  const auto& current = mapData::events(after);
  if (!original.is_array() || !current.is_array() || original.size() != current.size()) {
    return false;
  }

  for (std::size_t slot = 0; slot < original.size(); ++slot) {
    const auto& previous = original.at(slot);
    const auto& event = current.at(slot);
    if (previous == event) {
      continue;
    }

    if (!same(previous, event, "id") || !same(previous, event, "x") || !same(previous, event, "y")) {
      return false;
    }

    const auto pages = previous.find("pages");
    const auto edited = event.find("pages");
    if (pages == previous.end() || edited == event.end() || !pages->is_array() || !edited->is_array()) {
      return false;
    }

    const auto sameList = [&](const Json& left, const Json& right) {
      return same(left, right, "list");
    };
    if (std::ranges::equal(*pages, *edited, sameList)) {
      continue;
    }

    if (!std::in_range<int>(slot) || !trackDestinations(*pages, *edited, origin, static_cast<int>(slot), changes)) {
      return false;
    }
  }

  return true;
}

} // namespace

std::shared_ptr<const MapSplitLinks> MapSplit::updatedLinks(const Json& before, const Json& after, const std::shared_ptr<const MapSplitLinks>& origin) {
  RowChanges changes;
  if (!origin || !trackLinks(before, after, *origin, changes)) {
    return {};
  }

  if (changes.empty()) {
    return origin;
  }

  // Adjacent rows can shift into each other's old slots.
  auto updated = std::make_shared<MapSplitLinks>(*origin);
  for (const auto& change : changes) {
    updated->destinations.erase(change.first);
  }

  for (const auto& [previous, current] : changes) {
    updated->destinations.emplace(current, origin->destinations.at(previous));
  }

  return updated;
}

MapSplit::Error MapSplit::compose(const Json& source, int sourceId, const std::vector<Rect>& pieces, const std::vector<int>& ids, std::vector<Json>& maps, std::vector<MapEventLinks::Issue>& issues,
                                  int eventLimit, std::shared_ptr<const rpgm::MapSplitLinks>* origin) {
  if (sourceId <= 0 || !mapData::validMap(source) || pieces.size() < 2 || pieces.size() != ids.size()) {
    return Error::InvalidSource;
  }

  const int width = source.at("width").get<int>();
  const int height = source.at("height").get<int>();
  const std::size_t outside = pieces.size();
  std::vector<std::size_t> owners(static_cast<std::size_t>(width) * height, outside);
  std::set<int> claimed{sourceId};
  for (std::size_t index = 0; index < pieces.size(); ++index) {
    const auto& rect = pieces.at(index);
    if (ids.at(index) <= 0 || !claimed.insert(ids.at(index)).second) {
      return Error::InvalidDestination;
    }

    if (rect.x < 0 || rect.y < 0 || rect.width <= 0 || rect.height <= 0 || rect.x > width - rect.width || rect.y > height - rect.height) {
      return Error::OutsideMap;
    }

    for (int row = rect.y; row < rect.y + rect.height; ++row) {
      for (int column = rect.x; column < rect.x + rect.width; ++column) {
        auto& owner = owners.at((row * width) + column);
        if (owner != outside) {
          return Error::Overlap;
        }

        owner = index;
      }
    }
  }

  const MapEventLinks::Locate locate = [&](int column, int row) -> std::optional<MapEventLinks::Tile> {
    if (column < 0 || row < 0 || column >= width || row >= height) {
      return {};
    }

    const auto index = owners.at((row * width) + column);
    if (index == outside) {
      return {};
    }

    const auto& rect = pieces.at(index);
    return MapEventLinks::Tile{.mapId = ids.at(index), .x = column - rect.x, .y = row - rect.y};
  };

  Json settings = Json::object();
  for (const auto& [key, value] : source.items()) {
    if (key != "data" && key != "events") {
      settings.emplace(key, Json(value));
    }
  }

  const auto bytes = storage(settings);
  if (bytes > MAX_DUPLICATED_BYTES / pieces.size()) {
    return Error::SettingsSize;
  }

  auto remaining = (MAX_DUPLICATED_BYTES - (bytes * pieces.size())) / sizeof(Json);
  std::vector<std::vector<int>> residents(pieces.size());
  const auto& events = mapData::events(source);
  for (const auto& event : events) {
    if (!event.is_null()) {
      const auto index = owners.at((event.at("y").get<int>() * width) + event.at("x").get<int>());
      if (index != outside) {
        const int id = event.at("id").get<int>();
        if (eventLimit > 0 && id > eventLimit) {
          return Error::EventLimit;
        }

        residents.at(index).push_back(id);
      }
    }
  }

  auto split = origin != nullptr ? std::make_shared<MapSplitLinks>() : nullptr;
  std::vector<Json> outputs;
  std::vector<MapEventLinks::Issue> notices;
  for (std::size_t index = 0; index < pieces.size(); ++index) {
    const auto& rect = pieces.at(index);
    const auto& members = residents.at(index);
    const auto size = members.empty() ? 1U : static_cast<std::size_t>(members.back()) + 1;
    if (size - members.size() > remaining) {
      return Error::SparseSlots;
    }

    remaining -= size - members.size();
    auto& output = outputs.emplace_back(settings);
    output.at("width") = rect.width;
    output.at("height") = rect.height;
    output.emplace("data", crop(source, rect, width, height));

    std::array<MapEventLinks::Source, 1> links{};
    auto& local = links.front();
    local.mapId = sourceId;
    local.x = -rect.x;
    local.y = -rect.y;
    for (const int id : members) {
      local.eventIds.emplace(id, id);
    }

    Json::array_t slots(size);
    for (const int id : members) {
      auto& event = slots.at(id);
      event = events.at(id);
      event.at("x") = event.at("x").get<int>() - rect.x;
      event.at("y") = event.at("y").get<int>() - rect.y;
      auto found = MapEventLinks::remap(event, sourceId, ids.at(index), links, locate, nullptr, split.get(), nullptr);
      notices.insert(notices.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    }

    mapData::setEvents(output, std::move(slots));
  }

  if (origin != nullptr) {
    *origin = std::move(split);
  }

  maps = std::move(outputs);
  issues = std::move(notices);
  return Error::None;
}
} // namespace rpgm
