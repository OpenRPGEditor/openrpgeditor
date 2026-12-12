#include "Editor/Map/Tilemap/ITileView.hpp"

#include "Database/Database.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Graphics/Texture.hpp"

int ITileView::projectTileSize() {
  const Database* database = Database::instance();
  return database && database->system && database->system->tileSize() > 0 ? database->system->tileSize() : 48;
}

RenderImage ITileView::createRenderTexture(const int width, const int height) {
  RenderImage ri{width, height, false};
  ri.setFilterMode(RenderImage::FilterMode::Nearest);
  return ri;
}

void ITileView::clearRect(RenderImage& painter, const RectF& rect) {
  const auto oldComposition = painter.compositionMode();
  painter.setCompositionMode(RenderImage::CompositionMode::Clear);
  painter.eraseRect(rect);
  painter.setCompositionMode(oldComposition);
}
