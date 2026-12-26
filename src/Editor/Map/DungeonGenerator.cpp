#include "Editor/Map/DungeonGenerator.hpp"

#include "Database/AutotileUpdater.hpp"
#include "Database/Map.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"

#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>
#include <vector>

namespace editor {
bool DungeonGenerator::generate(nlohmann::ordered_json& map, const Options options, std::string& error) {
  error.clear();
  if (!MapOperations::valid(map)) {
    error = glacier::tr("Cannot generate a dungeon on an invalid map.");
    return false;
  }

  const int width = map.at("width").get<int>();
  const int height = map.at("height").get<int>();
  if (width < MIN_WIDTH || height < MIN_HEIGHT) {
    error = glacier::tr("A dungeon needs a map at least 3 tiles wide and 5 tiles high.");
    return false;
  }

  if (!TileHelper::isWallTopTile(options.roofTile) || TileHelper::getAutoTileShape(options.roofTile) != 0 || options.wallTile != options.roofTile + WALL_OFFSET || options.floorTile < FIRST_FLOOR ||
      options.floorTile > LAST_FLOOR || options.floorTile % 16 >= 8) {
    error = glacier::tr("Select a wall and a floor from the dungeon tiles.");
    return false;
  }

  // Only run the editor resource, with no plugin directory or project root.
  const auto bytes = glacier::Resource::read(std::format(":/assets/plugins/{}/src/main.as", IDENTIFIER));
  if (!bytes || bytes->empty()) {
    error = glacier::tr("The bundled dungeon generator is missing.");
    return false;
  }

  ore::script::PluginUi plugin;
  std::vector<int> tiles;
  const std::string source(bytes->begin(), bytes->end());
  if (!plugin.loadScript(source) || !plugin.generateDungeon(width, height, options, tiles)) {
    error = plugin.diagnostics().lastError();
    if (error.empty()) {
      error = glacier::tr("The dungeon generator could not create the map.");
    }

    return false;
  }

  Map generated(width, height);
  generated.disableSignals();
  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      generated.setTileAt(tiles.at((row * width) + column), column, row, 0);
    }
  }

  AutotileUpdater(generated).updateInRect(0, 0, width, height, 0);

  nlohmann::ordered_json::array_t data;
  data.reserve(generated.data().size());
  for (const auto& tile : generated.data()) {
    data.emplace_back(tile.value_or(0));
  }

  map.at("data") = std::move(data);
  return true;
}
} // namespace editor
