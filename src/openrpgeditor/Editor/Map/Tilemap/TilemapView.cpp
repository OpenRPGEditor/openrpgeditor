#include "Editor/Map/Tilemap/TilemapView.hpp"
#include "Database/Database.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Project/ResourceManager.hpp"

void TilemapView::setMap(const Map* map) {
  if (map == m_map) {
    return;
  }
  m_map = map;
  if (!m_map) {
    return;
  }
  setTileset(Database::instance()->tilesets->tileset(map->tilesetId()));
  createRenderImages();
  setDirtyRect(0, 0, m_map->width() + 1, m_map->height() + 1);
  m_frameDelay = 2;
}

void TilemapView::setTileSize(const int width, const int height) {
  if (width == tileWidth() && height == tileHeight()) {
    return;
  }
  ITileView::setTileSize(width, height);
  m_renderHelper = TileRenderHelper(width, height);
  if (m_map) {
    createRenderImages();
    setDirtyRect(0, 0, m_map->width() + 1, m_map->height() + 1);
    m_frameDelay = 2;
  }
}

void TilemapView::setTileset(const Tileset* tileset) {
  if (tileset == m_tileset) {
    return;
  }
  m_tileset = tileset;
  if (!m_tileset) {
    return;
  }
  for (int i = 0; i < 9; ++i) {
    if (m_tileset->tilesetName(i).empty()) {
      continue;
    }
    m_tilesetTextures[i] = ResourceManager::instance()->loadTilesetImage(m_tileset->tilesetName(i));
  }
}

void TilemapView::renderCharacter(EventPriority priority, const RectF& src, const RectF& dst, const Texture& tex) {
  const RenderImage& target = [priority, this]() -> RenderImage& {
    switch (priority) {
    case EventPriority::Below_character:
      return m_belowCharacterEvents;
    case EventPriority::Same_as_characters:
      return m_sameAsCharacterEvents;
    case EventPriority::Above_characters:
      return m_aboveCharacterEvents;
    }
    // Should never happen...
    return m_sameAsCharacterEvents;
  }();

  target.drawImage(src, tex, dst.toRect());
}
constexpr int tableEdgeVirtualId = 10000;

void TilemapView::renderTiles(RenderImage& target, const std::vector<std::optional<int>>& data, const Rect& area) {
  if (!m_map || !m_tileset || data.size() != m_map->data().size() || !area.isValid()) {
    return;
  }
  // The area's tiles as render() would draw them, read from the data, placed from the target's top left
  m_lowerTileIds.clear();
  m_upperTileIds.clear();
  m_overlay = &data;
  m_overlayArea = area;
  m_rendering = true;
  for (int y = std::max(area.top(), 0); y <= std::min(area.bottom(), m_map->height() - 1); ++y) {
    for (int x = std::max(area.left(), 0); x <= std::min(area.right(), m_map->width() - 1); ++x) {
      paintTiles(area.left(), area.top(), x - area.left(), y - area.top());
    }
  }
  m_rendering = false;
  m_overlay = nullptr;
  m_overlayArea = Rect{};

  if (!target.lock()) {
    return;
  }
  m_renderHelper.clearRect(target, {0.f, 0.f, area.width() * realTileWidth(), area.height() * realTileHeight()});
  for (const auto& [x, y, id] : m_lowerTileIds) {
    const RectF rect{static_cast<float>(x), static_cast<float>(y), realTileWidth(), realTileHeight()};
    if (id < 0) {
      m_renderHelper.drawShadowTile(target, rect, std::abs(id));
    } else if (id >= tableEdgeVirtualId) {
      m_renderHelper.drawTile(target, rect, id - tableEdgeVirtualId, m_tilesetTextures, true);
    } else {
      m_renderHelper.drawTile(target, rect, id, m_tilesetTextures, false);
    }
  }
  for (const auto& [x, y, id] : m_upperTileIds) {
    m_renderHelper.drawTile(target, {static_cast<float>(x), static_cast<float>(y), realTileWidth(), realTileHeight()}, id, m_tilesetTextures, false);
  }
  target.unlock();
  m_lowerTileIds.clear();
  m_upperTileIds.clear();
}

void TilemapView::render() {
  // What's changed, and what changed at the last render, which the buffer drawn on now hasn't had drawn yet
  const Rect region = m_dirtyRect | m_carriedDirtyRect;
  if (!m_map || !m_tileset || (m_frameDelay <= 0 && region.isNull())) {
    return;
  }

  m_lowerTileIds.clear();
  m_upperTileIds.clear();
  // Each dirty tile is cleared in both layers before it's drawn again: what was drawn there before, as a tool's
  // preview or an erased tile, would show through the transparent parts of what's there now, or where nothing is
  std::vector<RectF> dirtyTiles;
  for (int y = 0; y < m_map->height(); ++y) {
    for (int x = 0; x < m_map->width(); ++x) {
      if (!region.contains(x, y)) {
        continue;
      }
      dirtyTiles.emplace_back(x * realTileWidth(), y * realTileHeight(), realTileWidth(), realTileHeight());
      paintTiles(0, 0, x, y);
    }
  }

  if (!dirtyTiles.empty()) {
    m_lowerTiles.lock();
    for (const auto& rect : dirtyTiles) {
      m_renderHelper.clearRect(m_lowerTiles, rect);
    }
    // Now render all the tiles
    for (const auto& [x, y, id] : m_lowerTileIds) {
      float dx = x;
      float dy = y;
      if (id < 0) {
        m_renderHelper.drawShadowTile(m_lowerTiles, {dx, dy, realTileWidth(), realTileHeight()}, std::abs(id));
      } else if (id >= tableEdgeVirtualId) {
        m_renderHelper.drawTile(m_lowerTiles, {dx, dy, realTileWidth(), realTileHeight()}, id - tableEdgeVirtualId, m_tilesetTextures, true);
      } else {
        m_renderHelper.drawTile(m_lowerTiles, {dx, dy, realTileWidth(), realTileHeight()}, id, m_tilesetTextures, false);
      }
    }
    m_lowerTiles.unlock();
  }
  if (!dirtyTiles.empty()) {
    if (m_upperTiles.lock()) {
      for (const auto& rect : dirtyTiles) {
        m_renderHelper.clearRect(m_upperTiles, rect);
      }

      // Now render all the tiles
      for (const auto& [x, y, id] : m_upperTileIds) {
        float dx = x;
        float dy = y;
        m_renderHelper.drawTile(m_upperTiles, {dx, dy, realTileWidth(), realTileHeight()}, id, m_tilesetTextures, false);
      }
      m_upperTiles.unlock();
    }
  }

  if (m_frameDelay > 0) {
    m_frameDelay--;
  } else {
    if (m_debugTexture.lock()) {
      m_renderHelper.clearRect(m_debugTexture, {0, 0, m_map->width() * realTileWidth(), m_map->height() * realTileHeight()});
      for (int y = 0; y < m_map->height(); ++y) {
        for (int x = 0; x < m_map->width(); ++x) {
          if (!isTileDirty(x, y)) {
            continue;
          }
          m_debugTexture.fillRect({static_cast<float>(x) * realTileWidth(), static_cast<float>(y) * realTileHeight(), realTileWidth(), realTileHeight()}, Color(0, 0, 0, 127));
        }
      }
      m_debugTexture.unlock();
    }
    m_carriedDirtyRect = m_dirtyRect;
    clearDirtyRect();
  }
}

void TilemapView::paintTiles(const int startX, const int startY, const int x, const int y) {
  int mx = startX + x;
  int my = startY + y;
  float dx = x * realTileWidth();
  float dy = y * realTileHeight();

  int tileId0 = tileId(mx, my, 0);
  int tileId1 = tileId(mx, my, 1);
  int tileId2 = tileId(mx, my, 2);
  int tileId3 = tileId(mx, my, 3);
  int shadowBits = tileId(mx, my, 4);
  int upperTileId1 = tileId(mx, std::max(my - 1, 0), 4);

  if (isHigherTile(tileId0)) {
    m_upperTileIds.emplace_back(dx, dy, tileId0);
  } else {
    m_lowerTileIds.emplace_back(dx, dy, tileId0);
  }

  if (isHigherTile(tileId1)) {
    m_upperTileIds.emplace_back(dx, dy, tileId1);
  } else {
    m_lowerTileIds.emplace_back(dx, dy, tileId1);
  }

  m_lowerTileIds.emplace_back(dx, dy, -shadowBits);

  if (isTableTile(upperTileId1) && !isTableTile(tileId1)) {
    if (!TileHelper::isShadowingTile(tileId0)) {
      m_lowerTileIds.emplace_back(dx, dy, tableEdgeVirtualId + upperTileId1);
    }
  }

  if (isOverpassPosition(mx, my)) {
    m_upperTileIds.emplace_back(dx, dy, tileId2);
    m_upperTileIds.emplace_back(dx, dy, tileId3);
  } else {
    if (isHigherTile(tileId2)) {
      m_upperTileIds.emplace_back(dx, dy, tileId2);
    } else {
      m_lowerTileIds.emplace_back(dx, dy, tileId2);
    }

    if (isHigherTile(tileId3)) {
      m_upperTileIds.emplace_back(dx, dy, tileId3);
    } else {
      m_lowerTileIds.emplace_back(dx, dy, tileId3);
    }
  }
}
int TilemapView::tileId(const int x, const int y, const int z) const {

  if (!m_map) {
    return 0;
  }
  size_t index = (z * m_map->height() + y) * m_map->width() + x;

  size_t expectedSize = m_map->width() * m_map->height() * z;

  if (x < 0 || x >= m_map->width() || y < 0 || y >= m_map->height()) {
    // RPGM_INFO(std::string("tileId access: x=") + std::to_string(x) + ", y=" + std::to_string(y) + ", z=" + std::to_string(z) + ", width=" + std::to_string(m_map->width()) +
    //           ", height=" + std::to_string(m_map->height()) + ", layers=" + std::to_string(z) + ", index=" + std::to_string(index) + ", dataSize=" + std::to_string(m_map->data().size()) +
    //           ", expectedSize=" + std::to_string(expectedSize));
    return 0;
  }
  const auto& data = m_rendering && m_overlayArea.contains(x, y) ? *m_overlay : m_map->data();
  return data[(z * m_map->height() + y) * m_map->width() + x].value_or(0);
}

std::vector<int> TilemapView::layeredTiles(const int x, const int y) const {
  std::vector<int> ret;
  ret.reserve(4);

  for (int i = 0; i < 4; ++i) {
    ret.push_back(tileId(x, y, 3 - i));
  }

  return ret;
}
const std::vector<std::optional<int>>& TilemapView::tilesetFlags() const {
  // A reference, as passability is checked for every tile a character might move to
  static const std::vector<std::optional<int>> NoFlags;
  return m_tileset ? m_tileset->flags() : NoFlags;
}

std::vector<int> TilemapView::allTiles(const int x, const int y) const {
  if (!m_map) {
    return {};
  }

  std::vector<int> ret = layeredTiles(x, y);
  for (const auto eventsAt = m_map->eventsAt(x, y); const auto& event : eventsAt) {
    if (!event || !event->editor()) {
      continue;
    }

    const auto page = event->page(event->editor()->getSelectedPage());
    if (!page) {
      continue;
    }
    if (page->image().tileId() > 0) {
      ret.emplace_back(page->image().tileId());
    }
  }
  return ret;
}

bool TilemapView::checkPassage(const int x, const int y, const int bit) const {
  const auto& flags = tilesetFlags();
  const auto tiles = allTiles(x, y);

  for (int i = 0; i < tiles.size(); ++i) {
    const int flag = *flags[tiles[i]];
    if ((flag & 0x10) != 0) { // [*] No Effect
      continue;
    }
    if ((flag & bit) == 0) { // [o] Passable
      return true;
    }
    if ((flag & bit) == bit) { // [x] impassable
      return false;
    }
  }
  return false;
}

[[nodiscard]] bool TilemapView::isHigherTile(int tileId) const { return m_tileset->flag(tileId) & 0x10; }

[[nodiscard]] bool TilemapView::isTableTile(const int tileId) const { return TileHelper::isTileA2(tileId) && m_tileset->flag(tileId) & 0x80; }

[[nodiscard]] bool TilemapView::isOverpassPosition(const int mx, const int my) const { return false; }

void TilemapView::createRenderImages() {
  if (!m_map) {
    return;
  }
  const int realWidth = m_map->width() * realTileWidth();
  const int realHeight = m_map->height() * realTileHeight();
  m_lowerTiles = createRenderTexture(realWidth, realHeight);
  m_belowCharacterEvents = createRenderTexture(realWidth, realHeight);
  m_sameAsCharacterEvents = createRenderTexture(realWidth, realHeight);
  m_aboveCharacterEvents = createRenderTexture(realWidth, realHeight);
  m_upperTiles = createRenderTexture(realWidth, realHeight);
  m_debugTexture = createRenderTexture(realWidth, realHeight);
}