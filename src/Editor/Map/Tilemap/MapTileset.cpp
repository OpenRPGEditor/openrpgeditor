#include "Database/Database.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/TileHelper.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Map/Tilemap/MapTilesetPriv.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

namespace editor {
namespace {
using SheetNames = std::array<std::string, std::tuple_size_v<decltype(MapTiles::images)>>;

bool readTileset(const Project& project, int id, SheetNames& sheets, MapTileset& result, MapTileset::Use use, MapDrafts drafts) {
  auto& flags = result.tiles.flags;
  if (use == MapTileset::Use::Preview && drafts.tilesets != nullptr) {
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

  const Database* database = project.database.get();
  if (use == MapTileset::Use::Preview && database != nullptr && database->tilesets) {
    const auto* tileset = database->tilesets->tileset(id);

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
  const auto file = rpgm::files::dataFile(project.data, rpgm::files::TILESETS);
  const auto input = use == MapTileset::Use::Open ? project.documents->open(file) : project.documents->find(file);

  if (!input || !input->value().is_array() || static_cast<std::size_t>(id) >= input->value().size()) {
    return false;
  }

  const auto& row = input->value().at(static_cast<std::size_t>(id));

  if (!row.is_object() || (row.contains("id") && (!row.at("id").is_number_integer() || row.at("id") != id))) {
    return false;
  }

  if (use != MapTileset::Use::Preview) {
    const auto name = row.find("name");
    if (name == row.end() || !name->is_string()) {
      return false;
    }

    result.name = name->get<std::string>();
    result.world = row.contains("mode") && row.at("mode") == 0;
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

} // namespace

std::optional<MapTileset> MapTileset::resolve(const Project& project, int id, Use use, MapDrafts drafts) {
  if (!project.documents || project.documents->directory() != project.data.lexically_normal() || id < 0 || project.tileSize <= 0) {
    return {};
  }

  MapTileset result;
  SheetNames names;
  if (!readTileset(project, id, names, result, use, drafts)) {
    return {};
  }

  result.tiles.tileSize = project.tileSize;
  result.tiles.characterShift = project.characterShift;
  auto* resources = ResourceManager::instance();
  const bool current = resources->imagePath().lexically_normal() == (project.data.parent_path() / "img").lexically_normal();
  for (std::size_t slot = 0; slot < names.size(); ++slot) {
    const auto& sheet = names.at(slot);
    if (sheet.empty()) {
      continue;
    }

    if (!current || !ResourceManager::validSheetName(sheet)) {
      // Incomplete projects must still open so the user can repair them.
      if (use == Use::Open) {
        continue;
      }

      return {};
    }

    auto& image = result.tiles.images.at(slot);
    image = resources->loadTilesetImage(sheet);
    if (use == Use::Refresh && image.isNull()) {
      return {};
    }
  }

  return result;
}

bool MapState::loadTileset(const Project& project, bool opening) {
  if (!documents || documents != project.documents || path.parent_path().lexically_normal() != documents->directory()) {
    return false;
  }

  const auto id = source().find("tilesetId");
  if (id == source().end() || !id->is_number_integer() || *id < 0 || *id > std::numeric_limits<int>::max()) {
    return false;
  }

  auto replacement = MapTileset::resolve(project, id->get<int>(), opening ? MapTileset::Use::Open : MapTileset::Use::Refresh);
  if (!replacement) {
    return false;
  }

  tiles = std::move(replacement->tiles);
  tileset = std::move(replacement->name);
  worldTileset = replacement->world;
  return true;
}
} // namespace editor
