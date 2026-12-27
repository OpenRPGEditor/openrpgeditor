#ifndef ORE_MAP_TILESET_PRIV_HPP
#define ORE_MAP_TILESET_PRIV_HPP

#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include <cstdint>
#include <optional>
#include <string>

namespace editor {
struct Project;

// Build the complete replacement before changing the visible map or palette.
struct MapTileset {
  enum class Use : std::uint8_t {
    Open,
    Refresh,
    Preview,
  };

  std::string name;
  bool world{};
  MapTiles tiles;

  [[nodiscard]] static std::optional<MapTileset> resolve(const Project& project, int id, Use use, MapDrafts drafts = {});
};
} // namespace editor

#endif
