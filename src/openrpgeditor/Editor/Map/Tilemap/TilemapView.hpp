
#pragma once

#include "Database/Globals.hpp"

#include "Editor/Map/Tilemap/ITileView.hpp"
#include "Editor/Map/Tilemap/TileRenderHelper.hpp"
#include <array>
#include <string>
#include <vector>

class Tileset;
class Map;
class TilemapView : public ITileView {
public:
  TilemapView(const int tileWidth, const int tileHeight)
  : ITileView(tileWidth, tileHeight)
  , m_renderHelper(tileWidth, tileHeight) {
    m_lowerTiles.setFilterMode(RenderImage::FilterMode::Nearest);
    m_belowCharacterEvents.setFilterMode(RenderImage::FilterMode::Nearest);
    m_sameAsCharacterEvents.setFilterMode(RenderImage::FilterMode::Nearest);
    m_belowCharacterEvents.setFilterMode(RenderImage::FilterMode::Nearest);
    m_upperTiles.setFilterMode(RenderImage::FilterMode::Nearest);
  }

  static bool tilesetExists(const std::array<std::string, 9>& tilesetNames, const int idx) { return !tilesetNames[idx].empty(); }

  const Map* map() const { return m_map; }
  void setMap(const Map* map);
  const Tileset* tileset() const { return m_tileset; }
  void setTileset(const Tileset* tileset);
  void renderCharacter(EventPriority priority, const RectF& src, const RectF& dst, const Texture& tex);
  void render();

  // The map's cursor, as TilePalette has its: the tile it's on, as a rect, and that rect in pixels at the scale the map
  // is shown at. It follows the mouse while that's over the map, or moves a tile at a time from the keyboard, and keeps
  // the last tile it was on while it's hidden, so the keyboard picks up from there.
  enum class CursorMode {
    Mouse,
    Keyboard,
  };

  /**
   * The scale the map is shown at, which cursorPixelRect() and the points the cursor is moved to are at.
   */
  void setDisplayScale(float scale);
  [[nodiscard]] float displayScale() const { return m_displayScale; }
  // A tile's size as the map is shown
  [[nodiscard]] float displayTileWidth() const { return static_cast<float>(tileWidth()) * m_displayScale; }
  [[nodiscard]] float displayTileHeight() const { return static_cast<float>(tileHeight()) * m_displayScale; }
  /**
   * The tile at @p point, in pixels from the map's top left as it's shown.
   */
  [[nodiscard]] Point displayPointToTilePoint(const PointF& point) const;

  void setCursorRect(const Rect& rect);
  void eraseCursor() { setCursorRect({}); }
  [[nodiscard]] bool hasCursor() const { return m_cursorRect.isValid(); }
  [[nodiscard]] Rect cursorRect() const { return m_cursorRect; }
  [[nodiscard]] RectF cursorPixelRect() const { return m_cursorPixelRect; }
  /**
   * The tile the cursor is on, or was last on while it's hidden.
   */
  [[nodiscard]] Point cursorPoint() const { return m_cursorPoint; }
  /**
   * Puts the cursor on the tile at @p point, kept within the map.
   */
  void setCursorPoint(const Point& point);
  [[nodiscard]] CursorMode cursorMode() const { return m_cursorMode; }

  /**
   * The mouse is over the map at @p point, in pixels from its top left as it's shown: the cursor goes to the tile
   * there, or is hidden when that's off the map. The cursor follows the mouse from then on.
   */
  void onCursorHovered(const PointF& point);
  /**
   * Moves the cursor by @p dx and @p dy tiles, from where it was last if it's hidden, kept within the map. The
   * cursor follows the keyboard from then on.
   */
  void onCursorMoved(int dx, int dy);

  /**
   * Draws @p area's tiles from @p data, tile data the size of the map's, on @p target from its top left, as the map's
   * own are drawn: for a drawing tool's preview of tiles that aren't the map's yet. The lower and upper layers are drawn
   * together, and the map's own images aren't touched.
   */
  void renderTiles(RenderImage& target, const std::vector<std::optional<int>>& data, const Rect& area);
  // Redraws the whole map at the new size
  void setTileSize(int width, int height) override;

  [[nodiscard]] const RenderImage& lowerTiles() const { return m_lowerTiles; }
  [[nodiscard]] const RenderImage& belowCharacterEvents() const { return m_belowCharacterEvents; }
  [[nodiscard]] const RenderImage& sameAsCharacterEvents() const { return m_sameAsCharacterEvents; }
  [[nodiscard]] const RenderImage& aboveCharacterEvents() const { return m_belowCharacterEvents; }
  [[nodiscard]] const RenderImage& upperTiles() const { return m_upperTiles; }
  [[nodiscard]] const RenderImage& debugTexture() const { return m_debugTexture; }

  [[nodiscard]] bool isTileDirty(int x, int y) const { return m_dirtyRect.contains({x, y}); }
  /**
   * Which step of their animation A1 tiles are drawn at, see TileRenderHelper::setAnimationFrame(). The map's drawn
   * again when it changes.
   */
  void setAnimationFrame(int frame);
  [[nodiscard]] int animationFrame() const { return m_animationFrame; }
  void setTileDirty(const int x, const int y) { m_dirtyRect |= Rect(x, y, 1, 1); }
  void clearDirtyRect() { m_dirtyRect = Rect(); }
  void setDirtyRect(const int x, const int y, const int cols, const int rows) { m_dirtyRect |= Rect(x, y, cols, rows); }

  [[nodiscard]] const std::vector<std::optional<int>>& tilesetFlags() const;
  [[nodiscard]] int tileId(int x, int y, int z) const;
  [[nodiscard]] std::vector<int> layeredTiles(int x, int y) const;
  [[nodiscard]] std::vector<int> allTiles(int x, int y) const;
  [[nodiscard]] bool isHigherTile(int tileId) const;
  [[nodiscard]] bool isTableTile(int tileId) const;
  [[nodiscard]] bool isOverpassPosition(int mx, int my) const;
  [[nodiscard]] bool checkPassage(int x, int y, int bit) const;
  [[nodiscard]] bool isPassable(const int x, const int y, const int d) const { return checkPassage(x, y, (1 << (d / 2 - 1)) & 0x0f); }

private:
  // Tiles read in place of the map's within m_overlayArea while m_rendering, for renderTiles()
  const std::vector<std::optional<int>>* m_overlay{nullptr};
  Rect m_overlayArea;
  // Whether render() is reading the tiles, which is when the overlay's are read in place of the map's
  mutable bool m_rendering{false};

  struct TileInfo {
    int x;
    int y;
    int id;
  };

  void paintTiles(int startX, int startY, int x, int y);
  void createRenderImages();

  TileRenderHelper m_renderHelper;
  const Map* m_map = nullptr;
  const Tileset* m_tileset = nullptr;
  std::array<Texture, 9> m_tilesetTextures;
  RenderImage m_lowerTiles;
  RenderImage m_upperTiles;
  RenderImage m_belowCharacterEvents;
  RenderImage m_sameAsCharacterEvents;
  RenderImage m_aboveCharacterEvents;
  RenderImage m_debugTexture;
  Rect m_dirtyRect;
  std::vector<TileInfo> m_lowerTileIds;
  std::vector<TileInfo> m_upperTileIds;
  int m_frameDelay;
  int m_animationFrame{0};
  float m_displayScale{1.f};
  Rect m_cursorRect;
  RectF m_cursorPixelRect;
  Point m_cursorPoint;
  CursorMode m_cursorMode{CursorMode::Mouse};

  void updateCursorPixelRect();
};
