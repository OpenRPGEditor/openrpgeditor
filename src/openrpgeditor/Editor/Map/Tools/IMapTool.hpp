#pragma once

#include "Database/TilePainter.hpp"

#include "Editor/Graphics/Texture.hpp"
#include <optional>

#include <string>
#include <string_view>
#include <vector>

class Map;

/**
 * Where the cursor is on the map: the tile, and the quarter of a tile, counted in quarters from the map's top-left, so
 * tile x is quarters 2x and 2x + 1. Tools that draw shadows use the quarters.
 */
struct MapToolPoint {
  int x{0};
  int y{0};
  int quarterX{0};
  int quarterY{0};

  bool operator==(const MapToolPoint&) const = default;
};

/**
 * What a tool shows on the map before anything is drawn: the tiles it would change, and the quarters of tiles for
 * shadows. The map editor outlines them. When the cells would be drawn with the selection, lined up from
 * paintOrigin, the editor shows the tiles they'd get, autotiles joined up; otherwise it highlights them.
 */
struct MapToolPreview {
  std::vector<TilePainter::Cell> cells;
  std::vector<TilePainter::Cell> quarters;
  std::optional<TilePainter::Cell> paintOrigin;

  [[nodiscard]] bool empty() const { return cells.empty() && quarters.empty(); }
  void clear() {
    cells.clear();
    quarters.clear();
    paintOrigin.reset();
  }
};

/**
 * A stroke on the map, from when the mouse goes down to when it comes back up, or the cursor hovering over the map
 * when there's no stroke: what a tool draws on and with. Everything a stroke changes is one step in the map's history.
 */
class MapToolStroke {
public:
  /**
   * @p selection is what's selected in the tileset, regions included: in region mode its first cell's first layer is
   * the region.
   */
  MapToolStroke(Map& map, TilePainter painter, TilePainter::Stamp selection, bool regionMode, const MapToolPoint& start, MapToolPreview& preview);

  [[nodiscard]] Map& map() const { return m_map; }
  [[nodiscard]] TilePainter& painter() { return m_painter; }
  // Where the stroke began, where the cursor is now, and where it was at the last call
  [[nodiscard]] const MapToolPoint& start() const { return m_start; }
  [[nodiscard]] const MapToolPoint& point() const { return m_point; }
  [[nodiscard]] const MapToolPoint& previous() const { return m_previous; }
  void setPoint(const MapToolPoint& point) {
    m_previous = m_point;
    m_point = point;
  }

  [[nodiscard]] const TilePainter::Stamp& selection() const { return m_selection; }
  [[nodiscard]] bool hasSelection() const { return !m_selection.cells.empty(); }
  [[nodiscard]] bool isRegionMode() const { return m_regionMode; }
  [[nodiscard]] int region() const;

  /**
   * Draws the selection on @p cells: its tiles repeated, lined up from @p originX, @p originY, or in region mode the
   * region.
   */
  void paint(const std::vector<TilePainter::Cell>& cells, int originX, int originY);
  // Erases @p cells: layers 0 to 4, or in region mode the region
  void erase(const std::vector<TilePainter::Cell>& cells);

  // What's shown on the map, replacing what was
  void setPreview(std::vector<TilePainter::Cell> cells);
  // Shows @p cells with the tiles paint() would give them, the selection lined up from @p originX, @p originY
  void setPaintPreview(std::vector<TilePainter::Cell> cells, int originX, int originY);
  void setPreviewQuarters(std::vector<TilePainter::Cell> quarters);
  void clearPreview() { m_preview.clear(); }
  [[nodiscard]] const MapToolPreview& preview() const { return m_preview; }

  // The selection's cells laid out from @p x, @p y, as the Pencil draws them
  [[nodiscard]] std::vector<TilePainter::Cell> selectionCells(int x, int y) const;

private:
  Map& m_map;
  TilePainter m_painter;
  TilePainter::Stamp m_selection;
  bool m_regionMode;
  MapToolPoint m_start;
  MapToolPoint m_point;
  MapToolPoint m_previous;
  MapToolPreview& m_preview;
};

/**
 * A tool for drawing on the map, chosen on the Drawing Tools toolbar or in the Draw menu. The map editor calls
 * begin() when the mouse goes down on the map, move() each time the cursor goes to another tile, or another quarter
 * of one with usesQuarters(), and end() when the mouse comes up. Between strokes it calls hover() each time the cursor
 * moves, for the preview.
 *
 * Tools can be written in C++, or in AngelScript as plugins: see ScriptMapTool.
 */
class IMapTool {
public:
  virtual ~IMapTool() = default;

  /**
   * Identifies the tool, and its button in saved toolbar layouts, so it should stay the same between versions.
   */
  [[nodiscard]] virtual std::string_view identifier() const = 0;
  [[nodiscard]] virtual std::string name() const = 0;
  [[nodiscard]] virtual std::string description() const { return {}; }
  /**
   * Optional icon
   * @return \sa Texture The icon to display in the tools menu
   */
  [[nodiscard]] virtual Texture icon() const { return {}; }
  // An icon from the editor's icon font, shown on its toolbar button
  [[nodiscard]] virtual std::string fontIcon() const { return {}; }

  // Whether a stroke needs something selected in the tileset, strokes without one are ignored
  [[nodiscard]] virtual bool needsSelection() const { return true; }
  // Whether the tool moves a quarter of a tile at a time, as shadows are drawn
  [[nodiscard]] virtual bool usesQuarters() const { return false; }
  // What a stroke is called in the map's history
  [[nodiscard]] virtual std::string undoText(bool regionMode) const;

  virtual void begin(MapToolStroke& stroke) {}
  virtual void move(MapToolStroke& stroke) {}
  // The stroke was cancelled, with Escape or a right click, or as the map stopped being drawn: end() isn't called, and
  // the map editor takes back what the stroke drew
  virtual void cancel(MapToolStroke& stroke) {}
  virtual void end(MapToolStroke& stroke) {}
  // Shows what a stroke would draw from where the cursor is; the selection's cells, by default
  virtual void hover(MapToolStroke& stroke);
  // Puts the tool back as it was, when it's chosen again
  virtual void resetDefaults() {}
};
