#ifndef ORE_MAP_DUNGEON_GENERATOR_HPP
#define ORE_MAP_DUNGEON_GENERATOR_HPP

#include "Database/TileHelper.hpp"

#include <cstdint>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace editor {
class DungeonGenerator {
public:
  static constexpr const char* IDENTIFIER = "ore.dungeon";

  static constexpr int MIN_WIDTH = 3;
  static constexpr int MIN_HEIGHT = 5;
  static constexpr int WALL_OFFSET = 8 * 48;
  static constexpr int FIRST_FLOOR = TileHelper::TILE_ID_A5 + 16;
  static constexpr int LAST_FLOOR = FIRST_FLOOR + (2 * 16) + 7;

  struct Options {
    bool maze{};
    bool margins{};
    bool wide{};
    int roofTile{TileHelper::TILE_ID_A4};
    int wallTile{TileHelper::TILE_ID_A4 + WALL_OFFSET};
    int floorTile{FIRST_FLOOR};
    std::uint32_t seed{};
  };

  // On success only the six tile planes change. Failure leaves the entire map untouched.
  [[nodiscard]] static bool generate(nlohmann::ordered_json& map, Options options, std::string& error);
};
} // namespace editor

#endif
