#include "Editor/Map/MapPresetPreview.hpp"
#include "Database/Database.hpp" // IWYU pragma: keep
#include "Database/MapData.hpp"
#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapPresetStore.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Map/Tilemap/MapTilesetPriv.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Translation.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <png.h>
#include <pngconf.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
constexpr std::size_t PREVIEW_PLANES = 5;

const Json* source(const Project& project, MapTreeDocument& tree, int id, std::string& error) {
  error.clear();

  if (!project.documents || project.documents->directory() != project.data.lexically_normal() ||
      (project.database && project.database->documents && project.database->documents != project.documents) || project.tileSize <= 0 || id <= 0 || project.indexOfMap(id) < 0 ||
      tree.info(id) == nullptr) {
    error = tr("Select a map in the current project.");
    return nullptr;
  }

  const auto* map = tree.map(id);
  // Validate the six planes and the map dimensions before any arithmetic.
  if (map == nullptr || !MapOperations::valid(*map)) {
    error = trFormat("Cannot read map {}. Check its dimensions, tiles and events.", id);
    return nullptr;
  }

  return map;
}

std::optional<MapTiles> tilesFor(const Project& project, int id, std::string& error, MapDrafts drafts) {
  auto result = MapTileset::resolve(project, id, MapTileset::Use::Preview, drafts);
  if (!result) {
    error = trFormat("Cannot load tileset {} for this map.", id);
    return {};
  }

  return std::move(result->tiles);
}

std::vector<std::uint8_t> encode(const glacier::Image& image) {
  if (image.isNull()) {
    return {};
  }

  png_image png{};
  png.version = PNG_IMAGE_VERSION;
  png.width = image.width();
  png.height = image.height();
  png.format = PNG_FORMAT_RGBA;
  const auto cleanup = std::unique_ptr<png_image, decltype(&png_image_free)>(&png, png_image_free);
  const auto rgba = image.rgba8();
  png_alloc_size_t count{};

  if (rgba.size() != PNG_IMAGE_SIZE(png) || png_image_write_to_memory(&png, nullptr, &count, 0, rgba.data(), 0, nullptr) == 0) {
    return {};
  }

  std::vector<std::uint8_t> bytes(count);

  if (png_image_write_to_memory(&png, bytes.data(), &count, 0, rgba.data(), 0, nullptr) == 0) {
    return {};
  }

  bytes.resize(count);
  return bytes;
}
} // namespace

std::optional<MapTiles> MapPresetPreview::loadTiles(const Project& project, MapTreeDocument& tree, int sourceId, std::string& error, MapDrafts drafts) {
  const auto* map = source(project, tree, sourceId, error);
  return map != nullptr ? tilesFor(project, map->at("tilesetId").get<int>(), error, drafts) : std::nullopt;
}

std::optional<MapPresetPreview> MapPresetPreview::create(const Project& project, MapTreeDocument& tree, int sourceId, std::string& error, const MapState* canvas, MapDrafts drafts) {
  const auto* original = source(project, tree, sourceId, error);

  if (original == nullptr) {
    return {};
  }

  MapPresetPreview result;
  result.sourceId = sourceId;
  result.name = tree.info(sourceId)->at("name").get<std::string>();
  result.mz = project.database ? project.database->isMZ() : project.isMZ();
  result.map = *original;

  if (canvas != nullptr && canvas->documents == project.documents && canvas->entry.id == sourceId && canvas->isModified()) {
    // Same conflict rule as MapTreeDocument::capture, without making an undo
    // entry simply because the user opened and cancelled a preset dialog.
    auto updated = canvas->updated();
    if (updated.is_null()) {
      error = tr("Invalid map data.");
      return {};
    }

    const auto conflicts = [](const Json& current, const Json& previous, const Json& next) {
      return current != previous && current != next;
    };

    for (const auto* key : {"width", "height", "data"}) {
      if (conflicts(original->at(key), canvas->source().at(key), updated.at(key))) {
        error = tr("Reload the current map before creating a preset.");
        return {};
      }
    }

    if (conflicts(rpgm::mapData::events(*original), rpgm::mapData::events(canvas->source()), rpgm::mapData::events(updated))) {
      error = tr("Reload the current map before creating a preset.");
      return {};
    }

    result.map.at("data") = std::move(updated.at("data"));
    rpgm::mapData::copyEvents(result.map, updated);

    if (!MapOperations::valid(result.map)) {
      error = tr("Cannot create a preset from the current map edits.");
      return {};
    }
  }

  const auto tiles = tilesFor(project, result.map.at("tilesetId").get<int>(), error, drafts);

  if (!tiles) {
    return {};
  }

  const int width = result.map.at("width").get<int>();
  const int height = result.map.at("height").get<int>();
  const auto& data = result.map.at("data");
  // The fifth plane contains shadows. Regions and events remain in the preset.
  std::vector<int> cells;
  const auto count = PREVIEW_PLANES * static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  cells.reserve(count);

  for (std::size_t i = 0; i < count; ++i) {
    cells.push_back(data.at(i).get<int>());
  }

  result.png = encode(tiles->thumbnail(width, height, cells));

  if (result.png.empty()) {
    error = tr("Could not encode the map preview.");
    return {};
  }

  return result;
}

bool MapPresetPreview::save(const MapPresetStore& store, std::string_view presetName, std::string_view description) const {
  return sourceId > 0 && store.save(map, presetName, description, mz, png);
}
} // namespace editor
