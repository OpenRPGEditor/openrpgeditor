#include "Editor/Map/MapSplit.hpp"
#include "Database/MapData.hpp"
#include "Database/MapPlacement.hpp"
#include "Editor/Map/MapAssembly.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "glacier/core/Translation.hpp"

#include <cstddef>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Json = MapSplit::Json;
using glacier::tr;
constexpr int LAYERS = 6;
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

bool MapSplit::compose(const Json& source, int sourceId, const std::vector<Rect>& pieces, const std::vector<int>& ids, std::vector<Json>& maps, std::string& error,
                       std::vector<std::string>& warnings) {
  if (sourceId <= 0 || !MapOperations::valid(source) || pieces.size() < 2 || pieces.size() != ids.size()) {
    error = tr("Choose a valid map and at least two pieces.");
    return false;
  }

  const int width = source.at("width").get<int>();
  const int height = source.at("height").get<int>();
  const std::size_t outside = pieces.size();
  std::vector<std::size_t> owners(static_cast<std::size_t>(width) * height, outside);
  std::set<int> claimed{sourceId};
  for (std::size_t index = 0; index < pieces.size(); ++index) {
    const auto& rect = pieces.at(index);
    if (ids.at(index) <= 0 || !claimed.insert(ids.at(index)).second) {
      error = tr("Each piece needs a unique new map ID.");
      return false;
    }

    if (rect.x < 0 || rect.y < 0 || rect.width <= 0 || rect.height <= 0 || rect.x > width - rect.width || rect.y > height - rect.height) {
      error = tr("Keep each piece inside the source map.");
      return false;
    }

    for (int row = rect.y; row < rect.y + rect.height; ++row) {
      for (int column = rect.x; column < rect.x + rect.width; ++column) {
        auto& owner = owners.at((row * width) + column);
        if (owner != outside) {
          error = tr("Map pieces cannot overlap.");
          return false;
        }

        owner = index;
      }
    }
  }

  const MapAssembly::Locate locate = [&](int column, int row) -> std::optional<rpgm::MapPlacement> {
    if (column < 0 || row < 0 || column >= width || row >= height) {
      return {};
    }

    const auto index = owners.at((row * width) + column);
    if (index == outside) {
      return {};
    }

    const auto& rect = pieces.at(index);
    return rpgm::MapPlacement{.mapId = ids.at(index), .x = column - rect.x, .y = row - rect.y};
  };

  Json settings = Json::object();
  for (const auto& [key, value] : source.items()) {
    if (key != "data" && key != "events") {
      settings.emplace(key, Json(value));
    }
  }

  const auto bytes = storage(settings);
  if (bytes > MAX_DUPLICATED_BYTES / pieces.size()) {
    error = tr("Copying the map settings would use too much memory. Select fewer pieces.");
    return false;
  }

  auto remaining = (MAX_DUPLICATED_BYTES - (bytes * pieces.size())) / sizeof(Json);
  std::vector<std::vector<int>> residents(pieces.size());
  const auto& events = rpgm::mapData::events(source);
  for (const auto& event : events) {
    if (!event.is_null()) {
      const auto index = owners.at((event.at("y").get<int>() * width) + event.at("x").get<int>());
      if (index != outside) {
        residents.at(index).push_back(event.at("id").get<int>());
      }
    }
  }

  std::vector<Json> outputs;
  std::vector<std::string> notices;
  for (std::size_t index = 0; index < pieces.size(); ++index) {
    const auto& rect = pieces.at(index);
    const auto& members = residents.at(index);
    const auto size = members.empty() ? 1U : static_cast<std::size_t>(members.back()) + 1;
    if (size - members.size() > remaining) {
      error = tr("Preserving sparse event IDs would use too much memory. Select fewer pieces.");
      return false;
    }

    remaining -= size - members.size();
    auto& output = outputs.emplace_back(settings);
    output.at("width") = rect.width;
    output.at("height") = rect.height;
    output.emplace("data", crop(source, rect, width, height));

    std::vector<MapAssembly::Source> links(1);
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
      MapAssembly::remapEvent(event, {.mapId = sourceId}, ids.at(index), links, notices, locate);
    }

    rpgm::mapData::setEvents(output, std::move(slots));
  }

  maps = std::move(outputs);
  warnings = std::move(notices);
  error.clear();
  return true;
}
} // namespace editor
