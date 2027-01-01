#ifndef RPGM_DATABASE_AUTOTILEUPDATER_HPP
#define RPGM_DATABASE_AUTOTILEUPDATER_HPP

#include <functional>

class Map;

/**
 * Joins autotiles to their neighbors and updates the shadows cast onto the ground.
 * Flags select the directions to reconsider. Bits 0..3 are the diagonals clockwise
 * from upper left, and bits 4..7 are the cardinal directions clockwise from left.
 */
class AutotileUpdater {
public:
  using Read = std::function<int(int tileX, int tileY, int layer)>;
  using Write = std::function<void(int tileX, int tileY, int layer, int tile)>;

  // Callbacks receive only in-bounds cells on planes 0..4. Writes must be visible
  // to subsequent reads. Unchanged values never trigger a write.
  AutotileUpdater(int width, int height, Read read, Write write);
  explicit AutotileUpdater(Map& map, std::function<void(int tileX, int tileY)> changed = {});

  // All four tile planes. Layer 0 also determines automatic shadows on plane 4.
  void updateAll();
  void updateInRect(int left, int top, int width, int height, int layer);
  void updateAround(int tileX, int tileY, int layer);

  // One tile of neighbors looks into the edit. Wall joins can also change
  // along the full height of the affected columns. Supply the previous
  // tiles to preserve hand-painted edges where the automatic join did not change.
  void updateInRect(int left, int top, int width, int height, int layer, const Read& before);
  void updateAround(int tileX, int tileY, int layer, const Read& before);
  void update(int tileX, int tileY, int layer, unsigned flags);
  void updateShadow(int tileX, int tileY);

private:
  void updateTile(int tileX, int tileY, int layer, unsigned flags, bool refreshShadow);
  [[nodiscard]] int width() const;
  [[nodiscard]] int height() const;
  [[nodiscard]] bool isValid(int tileX, int tileY) const;
  [[nodiscard]] int read(int tileX, int tileY, int layer) const;
  [[nodiscard]] int floorTypeTile(int tileX, int tileY, int layer, unsigned flags, int tileId) const;

  struct WallSpan {
    int first;
    int last;
  };

  [[nodiscard]] WallSpan wallSpan(int tileX, int tileY, int layer, int tileId) const;
  [[nodiscard]] int wallTypeTile(int tileX, int tileY, int layer, unsigned flags, int tileId, WallSpan span) const;
  void extendWallJoins(int left, int top, int right, int bottom, int layer, const Read& before);
  [[nodiscard]] int waterfallTypeTile(int tileX, int tileY, int layer, unsigned flags, int tileId) const;
  [[nodiscard]] unsigned directionBit(int nextX, int nextY, int tileId, int layer, unsigned flags, bool edgeIsBorder) const;

  // A Map may be resized while its painting tools remain active.
  const Map* m_map{};
  int m_width;
  int m_height;
  Read m_read;
  Write m_write;
};

#endif
