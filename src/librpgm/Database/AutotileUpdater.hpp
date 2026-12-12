#pragma once

#include <functional>

class Map;

/**
 * Keeps a map's autotiles joined up: after tiles are drawn, each autotile around them is given the shape that joins it
 * to its neighbors of the same kind, as RPG Maker's editor does, and the shadows walls cast on the ground below them
 * are updated.
 *
 * Floors, walls and waterfalls each have their own shapes, see TileHelper. @p flags in what follows are the directions
 * to look at around a tile, one bit each: 0x01 up-left, 0x02 up-right, 0x04 down-right, 0x08 down-left, 0x10 left,
 * 0x20 up, 0x40 right, 0x80 down. Directions not looked at keep the shape the tile had.
 *
 * It works on the map alone, with plain tile coordinates, so the map editor, a tool or a plugin can use it the same
 * way.
 */
class AutotileUpdater {
public:
  /**
   * @p changed is called for each tile that's written, as the map editor does to redraw it.
   */
  explicit AutotileUpdater(Map& map, std::function<void(int x, int y)> changed = {})
  : m_map(map)
  , m_changed(std::move(changed)) {}

  // Every autotile on layers 0 and 1
  void updateAll();
  void updateInRect(int left, int top, int width, int height, int layer);
  // The tile at @p x, @p y, and the eight around it, after it was drawn
  void updateAround(int x, int y, int layer);
  void update(int x, int y, int layer, int flags);
  // The shadow at @p x, @p y: on the ground, with a wall to its left and up-left
  void updateShadow(int x, int y);

private:
  [[nodiscard]] int read(int x, int y, int layer) const;
  void write(int x, int y, int layer, int tileId);
  [[nodiscard]] bool isValid(int x, int y) const;

  [[nodiscard]] int floorTypeTile(int x, int y, int layer, int flags) const;
  [[nodiscard]] int wallTypeTile(int x, int y, int layer, int flags) const;
  [[nodiscard]] int waterfallTypeTile(int x, int y, int layer, int flags) const;
  // @p flags if the tile at @p nextX, @p nextY makes a border with @p tileId, otherwise 0; @p skipBorder takes any tile as one
  [[nodiscard]] int directionBit(int nextX, int nextY, int tileId, int layer, int flags, bool skipBorder) const;

  Map& m_map;
  std::function<void(int x, int y)> m_changed;
};
