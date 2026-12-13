#pragma once

#include "Editor/Graphics/Texture.hpp"
#include <array>

class RectF;
class RenderImage;
class TileRenderHelper {
public:
  TileRenderHelper(const int tileWidth, const int tileHeight)
  : m_tileWidth(tileWidth)
  , m_tileHeight(tileHeight) {}

  /**
   * Which step of their animation A1 tiles are drawn at, as RPG Maker's tilemap counts them: water surfaces cycle
   * through their sheet's columns 0, 1, 2, 1 and waterfalls through its rows 0, 1, 2.
   */
  void setAnimationFrame(const int frame) { m_animationFrame = frame; }
  [[nodiscard]] int animationFrame() const { return m_animationFrame; }

  void drawShadowTile(RenderImage& painter, const RectF& rect, int flags) const;
  void drawTile(RenderImage& painter, const RectF& rect, int tileId, const std::array<Texture, 9>& images, bool isTable) const;
  void drawNormalTile(RenderImage& painter, const RectF& rect, int tileId, const std::array<Texture, 9>& images) const;
  void drawAutoTile(RenderImage& painter, const RectF& rect, int tileId, const std::array<Texture, 9>& images, bool isTable) const;
  void drawRegionTile(RenderImage& painter, const RectF& rect, int region);
  void clearRect(RenderImage& painter, const RectF& rect) const;

private:
  int m_tileWidth;
  int m_tileHeight;
  int m_animationFrame{0};
};
