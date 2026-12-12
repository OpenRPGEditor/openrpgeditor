#pragma once

#include "Database/AutotileUpdater.hpp"

#include <array>
#include <functional>
#include <vector>

class Map;

/**
 * What the map editor's drawing tools do to a map's tiles, without the editor: drawing tiles from the tileset, erasing
 * them, and drawing and erasing regions. Autotiles are joined up around what's drawn, as AutotileUpdater does.
 *
 * Layers 0 to 3 are tiles, 4 is the shadows of walls and 5 is regions.
 */
class TilePainter {
public:
  // The region layer
  static constexpr int RegionLayer = 5;

  /**
   * A selection from the tileset to draw with: @p cells, row by row, each the tiles of layers 0 to 3, -1 for a layer
   * to leave as it is.
   */
  struct Stamp {
    int width{1};
    int height{1};
    std::vector<std::array<int, 4>> cells;
  };

  /**
   * @p changed is called for each tile that's written, as the map editor does to redraw it.
   */
  explicit TilePainter(Map& map, std::function<void(int x, int y)> changed = {});

  // The Pencil: draws @p stamp with its top-left cell at @p x, @p y
  void draw(int x, int y, const Stamp& stamp);
  // The Eraser: clears layers 0 to 4 at @p x, @p y
  void erase(int x, int y);
  void drawRegion(int x, int y, int region);
  void eraseRegion(int x, int y) { drawRegion(x, y, 0); }

private:
  void write(int x, int y, int layer, int tileId);

  Map& m_map;
  std::function<void(int x, int y)> m_changed;
  AutotileUpdater m_autotiles;
};
