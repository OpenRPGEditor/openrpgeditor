#include "Editor/Map/MapPresetPreview.hpp"
#include "Database/Database.hpp" // IWYU pragma: keep
#include "Database/DatabaseFiles.hpp"
#include "Database/MapData.hpp"
#include "Database/TileHelper.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapPresetStore.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <png.h>
#include <pngconf.h>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
constexpr std::size_t PREVIEW_PLANES = 5;
using SheetNames = std::array<std::string, std::tuple_size_v<decltype(MapTiles::images)>>;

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

bool readTileset(const Project& project, int id, SheetNames& sheets, std::vector<unsigned>& flags, MapDrafts drafts) {
  if (drafts.tilesets != nullptr) {
    const auto& records = drafts.tilesets->records();
    const auto match = std::ranges::find(records, id, &ProjectFiles::TilesetDocument::Record::index);
    if (match == records.end()) {
      return false;
    }

    sheets = match->sheets;
    for (const auto flag : match->flags) {
      if (flags.size() == TileHelper::TILE_ID_MAX) {
        break;
      }

      flags.push_back(flag);
    }

    return true;
  }

  if (project.database && project.database->tilesets) {
    const auto* tileset = project.database->tilesets->tileset(id);

    if (tileset == nullptr) {
      return false;
    }

    sheets = tileset->tilesetNames();

    for (const auto& value : tileset->flags()) {
      if (flags.size() == TileHelper::TILE_ID_MAX) {
        break;
      }

      flags.push_back(static_cast<unsigned>(value.value_or(0)));
    }

    return true;
  }

  // Command formatting keeps only tileset captions. The full project input
  // is already published by Project::read, including flags and nine sheets.
  const auto input = project.documents->find(rpgm::files::dataFile(project.data, rpgm::files::TILESETS));

  if (!input || !input->value().is_array() || static_cast<std::size_t>(id) >= input->value().size()) {
    return false;
  }

  const auto& row = input->value().at(static_cast<std::size_t>(id));

  if (!row.is_object() || (row.contains("id") && (!row.at("id").is_number_integer() || row.at("id") != id))) {
    return false;
  }

  const auto names = row.find("tilesetNames");

  if (names == row.end() || !names->is_array() || names->size() != sheets.size()) {
    return false;
  }

  for (std::size_t i = 0; i < sheets.size(); ++i) {
    if (!names->at(i).is_string()) {
      return false;
    }

    sheets.at(i) = names->at(i).get<std::string>();
  }

  if (const auto values = row.find("flags"); values != row.end() && values->is_array()) {
    const auto count = glacier::util::min(values->size(), static_cast<std::size_t>(TileHelper::TILE_ID_MAX));
    flags.reserve(count);

    for (std::size_t i = 0; i < count; ++i) {
      flags.push_back(values->at(i).is_number_integer() ? values->at(i).get<unsigned>() : 0U);
    }
  }

  return true;
}

std::optional<MapTiles> tilesFor(const Project& project, int id, std::string& error, MapDrafts drafts) {
  MapTiles tiles;
  tiles.tileSize = project.tileSize;
  tiles.characterShift = project.characterShift;
  SheetNames names;

  if (!readTileset(project, id, names, tiles.flags, drafts)) {
    error = trFormat("Cannot read tileset {} for this map.", id);
    return {};
  }

  auto* resources = ResourceManager::instance();
  const bool current = resources->imagePath().lexically_normal() == (project.data.parent_path() / "img").lexically_normal();

  for (std::size_t i = 0; i < names.size(); ++i) {
    if (names.at(i).empty()) {
      continue;
    }

    if (!current || !ResourceManager::validSheetName(names.at(i))) {
      error = trFormat("Cannot load images for tileset {} from this project.", id);
      return {};
    }

    tiles.images.at(i) = resources->loadTilesetImage(names.at(i));
  }

  return tiles;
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
    const auto conflicts = [](const Json& current, const Json& previous, const Json& next) {
      return current != previous && current != next;
    };

    for (const auto* key : {"width", "height", "data"}) {
      if (conflicts(original->at(key), canvas->source.at(key), updated.at(key))) {
        error = tr("Reload the current map before creating a preset.");
        return {};
      }
    }

    if (conflicts(rpgm::mapData::events(*original), rpgm::mapData::events(canvas->source), rpgm::mapData::events(updated))) {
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
