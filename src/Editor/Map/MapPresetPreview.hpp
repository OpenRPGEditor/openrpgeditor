#ifndef ORE_MAP_PRESET_PREVIEW_HPP
#define ORE_MAP_PRESET_PREVIEW_HPP

#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/MapPresetStore.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class MapTreeDocument;
struct MapState;
struct Project;

// The PNG and the map in a save dialog must describe the same revision, even
// if the selected tree row changes while the dialog is open.
struct MapPresetPreview {
  int sourceId{};
  std::string name;
  bool mz{};
  MapPresetStore::Json map;
  std::vector<std::uint8_t> png;

  // Dungeon generation also needs the target's sheets when it is off canvas.
  [[nodiscard]] static std::optional<MapTiles> loadTiles(const Project& project, MapTreeDocument& tree, int sourceId, std::string& error, MapDrafts drafts = {});
  [[nodiscard]] static std::optional<MapPresetPreview> create(const Project& project, MapTreeDocument& tree, int sourceId, std::string& error, const MapState* canvas = nullptr, MapDrafts drafts = {});
  [[nodiscard]] bool save(const MapPresetStore& store, std::string_view presetName, std::string_view description) const;
};
} // namespace editor

#endif
