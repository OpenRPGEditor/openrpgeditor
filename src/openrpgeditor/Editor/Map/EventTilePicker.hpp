#pragma once
#include "Editor/Dialogs/IDialogController.hpp"
#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Map/Tilemap/TilemapView.hpp"
#include "OREMath/Point.hpp"

#include <map>
#include <string>

class Map;
class MapInfo;
/**
 * Picks a tile on a map, like the MV editor's location dialog: the map's tiles and events, with the tile clicked on
 * selected and a double click choosing it. With a map tree, the map can be chosen too.
 */
class EventTilePicker final : public IDialogController {
public:
  explicit EventTilePicker(int mapId, bool showTree = true);

  std::tuple<bool, bool> draw() override;

  Point selectedTile() const { return m_selectedTile; }
  int selectedMap() const { return m_currentMap; }
  /**
   * Starts the picker on @p tile, scrolled to it.
   */
  void setSelectedTile(const Point& tile) {
    m_selectedTile = tile;
    m_scrollToSelection = true;
  }

private:
  void drawMapTreeRecursive(MapInfo& info);
  void drawMap(const ImVec2& size);
  void drawEvents(const Map& map, ImDrawList* drawList, const ImVec2& origin, float tileSize);
  [[nodiscard]] const Map* currentMap() const;
  [[nodiscard]] float tileSize() const;

  ModalDialog m_dialog{"event_tile_picker", 110, 32, ImGuiWindowFlags_NoScrollbar};
  TilemapView m_tilemap{48, 48};
  // Event sprites by character sheet, or by tile for events drawn with a tile
  std::map<std::string, CharacterSheet> m_sheets;
  int m_currentMap;
  Point m_selectedTile;
  bool m_showTree{true};
  bool m_scrollToSelection{true};
  // The map's scale, in quarter steps as the map editor's
  float m_scale{0.5f};

  std::map<int, bool> m_expandedState; // mapId -> expanded
};
