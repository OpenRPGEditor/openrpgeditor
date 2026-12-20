#pragma once

#include "Editor/Graphics/CheckerboardTexture.hpp"

#include "Database/AutotileUpdater.hpp"
#include "Database/MapInfos.hpp"
#include "Database/TilePainter.hpp"
#include "Editor/Events/EventEditor.hpp"
#include "Editor/Graphics/ParallaxTexture.hpp"
#include "Editor/Map/MapProperties.hpp"
#include "Editor/Map/RegionOutline.hpp"
#include "Editor/Map/Tilemap/TilemapView.hpp"
#include "Editor/Map/Tools/IMapTool.hpp"
#include "Editor/Project/Templates/Dialog/TemplateName.hpp"
#include "Editor/Project/Templates/Dialog/TemplatesEvent.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "OREMath/Rect.hpp"

#include <optional>
#include <unordered_map>

struct MainWindow;
struct Map;
struct MapInfo;

struct MapEditor {
  MapEditor(MainWindow* parent)
  : m_parent(parent) {}

  void draw();

  void setMap(MapInfo* info);
  EventEditor& eventEditor(Event& event);

  void clearLayers() {}

  // Zooms in or out by @p scale, around the cursor or the middle of the view
  void scale(const float scale) { m_requestedScale = m_requestedScale.value_or(m_mapScale) + scale; }
  void setScale(const float scale) { m_requestedScale = scale; }

  int tileCellX() const { return m_tilemapView.cursorPoint().x(); }
  int tileCellY() const { return m_tilemapView.cursorPoint().y(); }
  int tileAbsoluteX() const { return tileCellX() * tileSize(); }
  int tileAbsoluteY() const { return tileCellY() * tileSize(); }

  int tileSize() const;

  Event* selectedEvent() { return m_selectedEvent; }
  const Event* selectedEvent() const { return m_selectedEvent; }

  /**
   * Redraws every tile, for when the map's tiles were changed by something other than the map editor, like undo.
   */
  void refreshTiles();
  void setSelectedEvent(Event* event) {
    if (m_selectedEvent == event) {
      return;
    }
    m_selectedEvent = event;
    if (m_selectedEvent) {
      m_tilemapView.setCursorPoint({event->x(), event->y()});
      m_hasScrolled = false;
    }
  }

  bool scrolledToEvent() const { return m_hasScrolled; }

  Event* movingEvent() { return m_movingEvent; }
  const Event* movingEvent() const { return m_movingEvent; }
  void setMovingEvent(Event* event) { m_movingEvent = event; }

  TilemapView& tilemapView() { return m_tilemapView; }
  const TilemapView& tilemapView() const { return m_tilemapView; }

  bool prisonMode() const { return m_prisonMode; }
  void togglePrisonMode() { m_prisonMode ^= 1; }
  void setPrisonMode(const bool prisonMode) { m_prisonMode = prisonMode; }

  Map* map() { return m_mapInfo ? m_mapInfo->map() : nullptr; }
  const Map* map() const { return m_mapInfo ? m_mapInfo->map() : nullptr; }

  MainWindow* project() { return m_parent; }
  const MainWindow* project() const { return m_parent; }

  float zoom() const { return m_mapScale; }
  // The tile under the cursor and the event on it, for the status bar
  [[nodiscard]] std::string cursorInfo() const;

  Rect mapRect() const {
    if (!map()) {
      return {};
    }

    return Rect{0, 0, map()->width(), map()->height()};
  }

  bool isMapPointValid(const Point& point) const { return mapRect().contains(point); }
  bool isRegionMode() const { return m_regionMode; }

  int readMapData(const Point& point, const int layer) const {
    if (!map()) {
      return 0;
    }
    return map()->tileAt(point.x(), point.y(), layer);
  }

  void writeMapData(const Point& point, const int layer, const int tileId) {
    if (!map()) {
      return;
    }
    map()->setTileAt(tileId, point.x(), point.y(), layer);
    m_tilemapView.setTileDirty(point.x(), point.y());
  }

  double adjustX(double x);

  double adjustY(double y);

  double roundX(double x);

  double roundY(double y);

  double xWithDirection(double x, Direction d);

  double yWithDirection(double y, Direction d);

  double roundXWithDirection(double x, Direction d);

  double roundYWithDirection(double y, Direction d);

  bool isValid(const double x, const double y) const {
    if (!map()) {
      return false;
    }

    return mapRect().contains(x, y);
  }

  bool isPassable(const double x, const double y, Direction d) const { return m_tilemapView.isPassable(x, y, static_cast<int>(d)); }

  std::vector<Event*> eventsAtNoThrough(int x, int y) {
    if (!map()) {
      return {};
    }
    return map()->eventsAtNoThrough(x, y);
  }

  double deltaX(double x1, double x2) const {
    if (!map()) {
      return 0;
    }
    double result = x1 - x2;
    if (isLoopHorizontally() && std::abs(result) > map()->width() / 2) {
      if (result < 0) {
        result += map()->width();
      } else {
        result -= map()->width();
      }
    }

    return result;
  }

  double deltaY(const double y1, const double y2) const {
    if (!map()) {
      return 0;
    }
    double result = y1 - y2;
    if (isLoopVertically() && std::abs(result) > map()->height() / 2) {
      if (result < 0) {
        result += map()->height();
      } else {
        result -= map()->height();
      }
    }

    return result;
  }

  bool isLoopHorizontally() const {
    if (!map()) {
      return false;
    }

    return map()->scrollType() == ScrollType::Loop_Horizontally || map()->scrollType() == ScrollType::Loop_Both;
  }

  bool isLoopVertically() const {
    if (!map()) {
      return false;
    }
    return map()->scrollType() == ScrollType::Loop_Vertically || map()->scrollType() == ScrollType::Loop_Both;
  }

  void preRender() { m_tilemapView.render(); }

  bool isLadder(double x, double y) const;
  bool isBush(double x, double y) const;
  bool isCounter(double x, double y) const;
  bool isDamageFloor(double x, double y) const;

  bool checkLayeredTilesFlags(double x, double y, int bit) const;

private:
  void drawParallax(ImGuiWindow* win);
  void drawCursor(ImGuiWindow* win) const;
  // Zooms to @p scale, keeping what's at @p anchor, in pixels from the map's top left as it's shown, where it is
  void zoomTo(ImGuiWindow* win, float scale, const ImVec2& anchor);
  // Scrolls so the keyboard's cursor is a few tiles in from the edge of the view
  void keepCursorInView(ImGuiWindow* win);

  void drawGrid(ImGuiWindow* win);

  void handleEventDrag();

  void handleMouseInput(ImGuiWindow* win);
  // Strokes with the chosen drawing tool, and its preview
  void handleDrawing(const ImGuiWindow* win);
  // Ends the stroke, as one step in the map's history
  void finishStroke();
  // Ends the stroke without drawing anything, taking back what it drew
  void cancelStroke();
  void drawToolPreview(ImGuiWindow* win) const;
  // The tool's region's outline, kept while the region stays the same, as a flood fill's covers the whole map
  struct CachedOutline {
    std::vector<TilePainter::Cell> cells;
    std::vector<RegionOutline::Segment> segments;
  };
  mutable CachedOutline m_cellsOutline;
  mutable CachedOutline m_quartersOutline;
  // Where the cursor is, for the drawing tools
  [[nodiscard]] MapToolPoint toolPoint(const ImGuiWindow* win) const;
  // What's selected in the tileset
  [[nodiscard]] TilePainter::Stamp toolSelection() const;

  void handleKeyboardShortcuts();

  // The drawing tools' work on the open map, redrawing each tile that changes
  TilePainter painter();
  // The open map's autotiles, redrawing each tile that changes
  AutotileUpdater autotiles();
  // After drawing at @p point: joins up the autotiles around it, unless regions are being drawn
  void updateAutotilesAroundPoint(const Point& point, int layer);
  void updateAllAutotiles();

  MainWindow* m_parent;
  std::unordered_map<int, std::unique_ptr<EventEditor>> m_editors;
  MapInfo* m_mapInfo = nullptr;
  float m_mapScale = 1.f;
  // A zoom asked for from outside the map's window, made when it's next drawn
  std::optional<float> m_requestedScale;
  double m_initialScrollX = 0.0;
  double m_initialScrollY = 0.0;
  bool m_initialScrollSet = false;

  int m_tileId{};
  ParallaxTexture m_parallaxTexture;
  CheckerboardTexture m_checkeredBack;
  Event* m_movingEvent = nullptr;
  Event* m_selectedEvent = nullptr;
  bool m_hasScrolled = true;
  bool m_prisonMode{true};
  bool m_regionMode{false};
  bool m_templateSaving{false};

  std::optional<TemplatePicker> m_templatePicker;
  std::optional<TemplatesEvent> m_eventProperties;
  std::optional<TemplateName> m_templateNamePicker;
  std::optional<Event> m_templateEvent;
  TilemapView m_tilemapView{48, 48};

  int m_movingEventX = -1;
  int m_movingEventY = -1;
  int m_tempMapWidth = 0;
  int m_tempMapHeight = 0;

  // The map's tiles when the current stroke started, for the stroke's undo step
  std::optional<std::vector<std::optional<int>>> m_strokeBefore;
  std::string m_strokeText;
  std::optional<MapToolStroke> m_stroke;
  // Kept for the stroke even if a plugin removes it meanwhile
  std::shared_ptr<IMapTool> m_strokeTool;
  MapToolPreview m_toolPreview;
  // What the hover preview was worked out for
  struct HoverState {
    const IMapTool* tool{nullptr};
    MapToolPoint point;
    bool regionMode{false};
    TilePainter::Stamp selection;
    bool operator==(const HoverState& other) const {
      return tool == other.tool && point == other.point && regionMode == other.regionMode && selection.width == other.selection.width && selection.height == other.selection.height &&
             selection.cells == other.selection.cells;
    }
  };
  std::optional<HoverState> m_hover;
  // The frame the map last handled drawing, to tell when it missed frames, as when it wasn't shown
  int m_lastDrawingFrame{-1};
  bool m_rightClickCancelled{false};

  /**
   * The tiles a tool's preview would draw, shown over the map's: the preview painted on a copy of the map's tiles, as
   * the tool would, its changed cells drawn into an image of their own, redrawn whole when the preview changes. The
   * map and its images aren't touched.
   */
  void updateGhost();
  void clearGhost();
  void drawGhost(ImGuiWindow* win) const;
  // Whether the map's tiles in or next to what the ghost changed are no longer what it was painted on
  [[nodiscard]] bool ghostIsStale() const;
  struct GhostKey {
    std::vector<TilePainter::Cell> cells;
    TilePainter::Cell origin;
    bool regionMode{false};
    TilePainter::Stamp selection;
    bool operator==(const GhostKey& other) const {
      return cells == other.cells && origin == other.origin && regionMode == other.regionMode && selection.width == other.selection.width && selection.height == other.selection.height &&
             selection.cells == other.selection.cells;
    }
  };
  std::optional<GhostKey> m_ghostKey;
  std::optional<Map> m_ghostMap;
  // The map's tiles the ghost was painted on
  std::vector<std::optional<int>> m_ghostBase;
  // The cells it changes, row by row, and the area they're in, which the image has
  std::vector<TilePainter::Cell> m_ghostCells;
  Rect m_ghostArea;
  RenderImage m_ghostImage;
};
