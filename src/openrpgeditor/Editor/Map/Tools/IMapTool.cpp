#include "Editor/Map/Tools/IMapTool.hpp"

#include "orei18n.hpp"

MapToolStroke::MapToolStroke(Map& map, TilePainter painter, TilePainter::Stamp selection, const bool regionMode, const MapToolPoint& start, MapToolPreview& preview)
: m_map(map)
, m_painter(std::move(painter))
, m_selection(std::move(selection))
, m_regionMode(regionMode)
, m_start(start)
, m_point(start)
, m_previous(start)
, m_preview(preview) {}

int MapToolStroke::region() const { return m_selection.cells.empty() ? 0 : m_selection.cells[0][0]; }

void MapToolStroke::paint(const std::vector<TilePainter::Cell>& cells, const int originX, const int originY) {
  if (m_regionMode) {
    m_painter.fillRegion(cells, region());
  } else {
    m_painter.fill(cells, m_selection, originX, originY);
  }
}

void MapToolStroke::erase(const std::vector<TilePainter::Cell>& cells) {
  if (m_regionMode) {
    m_painter.fillRegion(cells, 0);
  } else {
    m_painter.erase(cells);
  }
}

void MapToolStroke::setPreview(std::vector<TilePainter::Cell> cells) {
  m_preview.cells = std::move(cells);
  m_preview.quarters.clear();
  m_preview.paintOrigin.reset();
}

void MapToolStroke::setPaintPreview(std::vector<TilePainter::Cell> cells, const int originX, const int originY) {
  setPreview(std::move(cells));
  m_preview.paintOrigin = TilePainter::Cell{originX, originY};
}

void MapToolStroke::setPreviewQuarters(std::vector<TilePainter::Cell> quarters) {
  m_preview.cells.clear();
  m_preview.quarters = std::move(quarters);
  m_preview.paintOrigin.reset();
}

std::vector<TilePainter::Cell> MapToolStroke::selectionCells(const int x, const int y) const {
  // Regions are drawn one tile at a time
  const int width = m_regionMode ? 1 : std::max(1, m_selection.width);
  const int height = m_regionMode ? 1 : std::max(1, m_selection.height);
  return TilePainter::rectangleCells(x, y, x + width - 1, y + height - 1);
}

std::string IMapTool::undoText(const bool regionMode) const { return regionMode ? tr("Paint Regions") : tr("Paint Tiles"); }

// What a click would draw, as the Pencil does
void IMapTool::hover(MapToolStroke& stroke) { stroke.setPaintPreview(stroke.selectionCells(stroke.point().x, stroke.point().y), stroke.point().x, stroke.point().y); }
