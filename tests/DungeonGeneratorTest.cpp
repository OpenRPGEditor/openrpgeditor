#include "Editor/Map/DungeonGenerator.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Resource.hpp"

#include <cstddef>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace {
using editor::DungeonGenerator;
using editor::MapOperations;
using Options = DungeonGenerator::Options;
using Json = MapOperations::Json;

bool connected(const Json::array_t& data, int width, int height, int floor) {
  const int size = width * height;
  std::vector<bool> visited(size);
  std::vector<int> queue;
  int floors = 0;
  for (int cell = 0; cell < size; ++cell) {
    if (data.at(cell) == floor) {
      ++floors;
      if (queue.empty()) {
        queue.push_back(cell);
        visited.at(cell) = true;
      }
    }
  }

  const auto visit = [&](int index) {
    if (!visited.at(index) && data.at(index) == floor) {
      queue.push_back(index);
      visited.at(index) = true;
    }
  };

  std::size_t next = 0;

  while (next < queue.size()) {
    const int cell = queue.at(next++);
    if ((cell % width) > 0) {
      visit(cell - 1);
    }

    if ((cell % width) + 1 < width) {
      visit(cell + 1);
    }

    if (cell >= width) {
      visit(cell - width);
    }

    if (cell + width < size) {
      visit(cell + width);
    }
  }

  return floors > 0 && std::cmp_equal(queue.size(), floors);
}

bool check(int width, int height, Options options) {
  const int size = width * height;
  Json map = MapOperations::create(width, height);
  map.at("events") = Json::array({nullptr, {{"id", 1}, {"x", 1}, {"y", 2}, {"pages", Json::array()}, {"extra", "unchanged"}}});
  map.emplace("extra", Json{{"nested", 123}});
  map.at("data") = Json::array_t(6UZ * static_cast<std::size_t>(size), 17);
  std::string error = "old error";
  if (!DungeonGenerator::generate(map, options, error) || !error.empty()) {
    std::cerr << width << " x " << height << " maze=" << options.maze << " seed=" << options.seed << " " << error << '\n';
    return false;
  }

  if (!MapOperations::valid(map) || map.at("events").at(1).at("extra") != "unchanged" || map.at("extra").at("nested") != 123) {
    return false;
  }

  const auto& cells = map.at("data").get_ref<const Json::array_t&>();
  if (cells.size() != 6UZ * static_cast<std::size_t>(size) || !connected(cells, width, height, options.floorTile)) {
    return false;
  }

  bool roof = false;
  bool wall = false;
  bool shaped = false;
  bool shadow = false;
  for (int cell = 0; cell < size; ++cell) {
    const int tile = cells.at(cell).get<int>();
    if (TileHelper::isSameKindTile(tile, options.roofTile)) {
      roof = true;
    } else if (TileHelper::isSameKindTile(tile, options.wallTile)) {
      wall = true;
    } else if (tile != TileHelper::TILE_ID_A5 && tile != options.floorTile) {
      return false;
    }

    if (TileHelper::isTileA4(tile) && TileHelper::getAutoTileShape(tile) != 0) {
      shaped = true;
    }

    if (cells.at(size + cell) != 0 || cells.at((2 * size) + cell) != 0 || cells.at((3 * size) + cell) != 0 || cells.at((5 * size) + cell) != 0) {
      return false;
    }

    if (cells.at((4 * size) + cell) != 0 && cells.at((4 * size) + cell) != 5) {
      return false;
    }

    shadow |= cells.at((4 * size) + cell) == 5;
    if (options.margins && width >= 32 && height >= 24 && (cell % width < 7 || (cell % width) >= width - 7 || cell / width < 4 || cell / width >= height - 4) && tile != TileHelper::TILE_ID_A5) {
      return false;
    }
  }

  return roof && wall && shaped && shadow;
}

bool rejected(Json map, Options options = {}) {
  const auto before = map;
  std::string error;
  return !DungeonGenerator::generate(map, options, error) && !error.empty() && map == before;
}

bool invalidOutput(const std::string& body) {
  ore::script::PluginUi plugin;
  const std::string script =
      "class Broken : EditorPlugin {}\n"
      "array<int>@ generateDungeon(int w, int h, bool maze, bool margins, bool wide, int roof, int wall, int floor, uint seed) { " +
      body + " }";
  std::vector<int> tiles{42};
  return plugin.loadScript(script) && !plugin.generateDungeon(3, 5, {}, tiles) && plugin.diagnostics().hasErrors() && tiles == std::vector<int>{42};
}
} // namespace

int main() {
  const auto bytes = glacier::Resource::read(":/assets/plugins/ore.dungeon/src/main.as");
  if (!bytes) {
    return 1;
  }

  ore::script::PluginUi plugin;
  const std::string source(bytes->begin(), bytes->end());
  std::string bytecode;
  if (!plugin.compileScript(source, "main.as", bytecode) || bytecode.empty() || !plugin.loadScript(source)) {
    std::cerr << plugin.diagnostics().lastError() << '\n';
    return 2;
  }

  std::vector<int> tiles;
  if (!plugin.generateDungeon(3, 5, {}, tiles) || tiles != std::vector<int>{5888, 5888, 5888, 5888, 6272, 5888, 5888, 6272, 5888, 5888, 1552, 5888, 5888, 5888, 5888}) {
    return 3;
  }

  if (plugin.generateDungeon(2, 5, {}, tiles) || plugin.generateDungeon(3, 4, {}, tiles) || plugin.generateDungeon(257, 5, {}, tiles) || plugin.generateDungeon(3, 5, {.floorTile = 1536}, tiles) ||
      !plugin.generateDungeon(3, 5, {}, tiles)) {
    return 4;
  }

  for (const bool maze : {false, true}) {
    for (const bool wide : {false, true}) {
      for (const bool margins : {false, true}) {
        const Options options{.maze = maze, .margins = margins, .wide = wide, .roofTile = 7760, .wallTile = 8144, .floorTile = 1591, .seed = 0xffffffffU};
        for (const auto& [width, height] : {std::pair{3, 5}, {4, 6}, {17, 13}, {42, 31}, {43, 32}}) {
          if (!check(width, height, options)) {
            return 5;
          }
        }
      }
    }

    if (!check(256, 256, {.maze = maze}) || !check(3, 256, {.maze = maze, .wide = true}) || !check(256, 5, {.maze = maze, .margins = true})) {
      return 6;
    }

    auto map = MapOperations::create(49, 38);
    Options options{.maze = maze, .seed = 12345};
    std::string error;
    if (!DungeonGenerator::generate(map, options, error)) {
      return 7;
    }

    const auto original = map;
    if (!DungeonGenerator::generate(map, options, error) || map != original) {
      return 8;
    }

    ++options.seed;
    if (!DungeonGenerator::generate(map, options, error) || map == original) {
      return 9;
    }

    --options.seed;
    options.wide = true;
    if (!DungeonGenerator::generate(map, options, error) || map == original) {
      return 10;
    }
  }

  auto invalid = MapOperations::create();
  invalid.at("width") = 0x100000011ULL;
  if (!rejected(invalid) || !rejected(MapOperations::create(2, 5)) || !rejected(MapOperations::create(3, 4)) || !rejected(nullptr)) {
    return 11;
  }

  for (const Options options : {Options{.roofTile = 5889}, Options{.wallTile = 5888}, Options{.floorTile = 1536}, Options{.floorTile = 1560}, Options{.floorTile = 8192}}) {
    if (!rejected(MapOperations::create(), options)) {
      return 12;
    }
  }

  for (const auto* body :
       {"return null;", "return array<int>(14, 1552);", "return array<int>(16, 1552);", "return array<int>(15, 1536);", "array<int> result(15, 1552); result[7] = 9999; return result;"}) {
    if (!invalidOutput(body)) {
      return 13;
    }
  }

  return 0;
}
