#pragma once

#include "Database/AutotileUpdater.hpp"
#include "Database/TileHelper.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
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
  // The layer of the shadows walls cast, each tile's value has one bit per quarter of it
  static constexpr int skShadowLayer = TileHelper::gkShadowLayer;
  // The region layer
  static constexpr int skRegionLayer = TileHelper::gkRegionLayer;

  struct Cell {
    int x{0};
    int y{0};
    bool operator==(const Cell&) const = default;
  };

  // Read a map or a set of live layers without materializing another Map.
  static unsigned shadowBit(int quarterX, int quarterY);

  struct Grid {
    int width{};
    int height{};
    AutotileUpdater::Read read;

    [[nodiscard]] int tileAt(int tileX, int tileY, int layer) const;
    [[nodiscard]] bool hasShadow(int quarterX, int quarterY) const;

    // Omit the plane to match all four tile layers. Regions match by exact ID.
    [[nodiscard]] std::vector<Cell> floodCells(int tileX, int tileY, std::optional<int> plane = std::nullopt) const;
  };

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

  void eraseRegion(int x, int y) {
    drawRegion(x, y, 0);
  }

  /**
   * Fills @p cells with @p stamp repeated, laid out as if its top-left cell were at @p originX, @p originY, so a pattern
   * lines up the same way however the cells were picked.
   */
  void fill(const std::vector<Cell>& cells, const Stamp& stamp, int originX, int originY);
  void erase(const std::vector<Cell>& cells);
  // Replace the four-connected region at a row-major offset in a single layer.
  static bool floodRegion(std::vector<std::uint16_t>& regions, int width, int first, std::uint16_t value);

  void fillRegion(const std::vector<Cell>& cells, int region);

  /**
   * Shadows are drawn a quarter of a tile at a time, @p quarterX and @p quarterY count quarters: tile x is quarters 2x
   * and 2x + 1.
   */
  [[nodiscard]] bool hasShadow(int quarterX, int quarterY) const;
  void setShadow(int quarterX, int quarterY, bool shadow);

  // The cells of the rectangle with corners @p x0, @p y0 and @p x1, @p y1, which can be given either way round
  [[nodiscard]] static std::vector<Cell> rectangleCells(int x0, int y0, int x1, int y1);
  // The cells on the line from @p x0, @p y0 to @p x1, @p y1, both ends included, for a stroke the cursor jumped across
  [[nodiscard]] static std::vector<Cell> lineCells(int x0, int y0, int x1, int y1);
  // The cells of the ellipse that fits in that rectangle
  [[nodiscard]] static std::vector<Cell> ellipseCells(int x0, int y0, int x1, int y1);
  /**
   * The cells joined to @p tileX, @p tileY, up, down, left or right, that have the same tiles on layers 0 to 3, or with
   * @p regions the same region. Autotiles of the same kind count as the same, whatever their shape.
   */
  [[nodiscard]] static std::vector<Cell> floodCells(const Map& map, int tileX, int tileY, bool regions);

private:
  void write(int x, int y, int layer, int tileId);

  Map& m_map;
  std::function<void(int x, int y)> m_changed;
  AutotileUpdater m_autotiles;
};
