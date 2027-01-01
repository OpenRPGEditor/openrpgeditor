#include "Database/MapSplit.hpp"
#include "Database/MapData.hpp"
#include "Database/MapEventLinks.hpp"
#include "Database/MapTransform.hpp"
#include "Database/TilePainter.hpp"

#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <utility>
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
} // namespace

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
