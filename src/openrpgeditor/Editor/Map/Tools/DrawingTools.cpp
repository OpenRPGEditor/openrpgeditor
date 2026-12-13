#include "Editor/Map/Tools/DrawingTools.hpp"

#include "IconsFontAwesome6.h"
#include "orei18n.hpp"

#include <algorithm>

namespace {
// The cells a stroke went over since the last call, so none are missed when the cursor jumps
std::vector<TilePainter::Cell> strokeCells(const MapToolStroke& stroke) { return TilePainter::lineCells(stroke.previous().x, stroke.previous().y, stroke.point().x, stroke.point().y); }

// The selection's cells laid out from each of @p cells, each once
std::vector<TilePainter::Cell> selectionCellsAlong(const MapToolStroke& stroke, const std::vector<TilePainter::Cell>& cells) {
  std::vector<TilePainter::Cell> covered;
  for (const auto& [x, y] : cells) {
    for (const auto& cell : stroke.selectionCells(x, y)) {
      if (std::ranges::find(covered, cell) == covered.end()) {
        covered.push_back(cell);
      }
    }
  }
  return covered;
}
} // namespace

std::string PencilMapTool::name() const { return tr("Pencil"); }
std::string PencilMapTool::description() const { return tr("Draws the selected tiles. Autotiles join up with the tiles around them."); }
std::string PencilMapTool::fontIcon() const { return ICON_FA_PENCIL; }

void PencilMapTool::begin(MapToolStroke& stroke) {
  stroke.paint(stroke.selectionCells(stroke.point().x, stroke.point().y), stroke.start().x, stroke.start().y);
  stroke.clearPreview();
}

void PencilMapTool::move(MapToolStroke& stroke) { stroke.paint(selectionCellsAlong(stroke, strokeCells(stroke)), stroke.start().x, stroke.start().y); }

std::string ShapeMapTool::name() const { return m_shape == Shape::Rectangle ? tr("Rectangle") : tr("Ellipse"); }
std::string ShapeMapTool::description() const { return m_shape == Shape::Rectangle ? tr("Drag to fill a rectangle with the selected tiles.") : tr("Drag to fill an ellipse with the selected tiles."); }
std::string ShapeMapTool::fontIcon() const { return m_shape == Shape::Rectangle ? ICON_FA_SQUARE : ICON_FA_CIRCLE; }

std::vector<TilePainter::Cell> ShapeMapTool::cells(const MapToolStroke& stroke) const {
  const auto& [startX, startY, startQuarterX, startQuarterY] = stroke.start();
  const auto& [x, y, quarterX, quarterY] = stroke.point();
  return m_shape == Shape::Rectangle ? TilePainter::rectangleCells(startX, startY, x, y) : TilePainter::ellipseCells(startX, startY, x, y);
}

// Nothing is drawn until the stroke ends, until then it's shown, lined up as it'll be drawn
void ShapeMapTool::move(MapToolStroke& stroke) { stroke.setPaintPreview(cells(stroke), std::min(stroke.start().x, stroke.point().x), std::min(stroke.start().y, stroke.point().y)); }

void ShapeMapTool::end(MapToolStroke& stroke) {
  // The pattern lines up from the shape's top-left
  stroke.paint(cells(stroke), std::min(stroke.start().x, stroke.point().x), std::min(stroke.start().y, stroke.point().y));
  stroke.clearPreview();
}

std::string FloodFillMapTool::name() const { return tr("Flood Fill"); }
std::string FloodFillMapTool::description() const { return tr("Fills the area with the same tiles as where it's clicked, or the same region."); }
std::string FloodFillMapTool::fontIcon() const { return ICON_FA_BUCKET; }

void FloodFillMapTool::begin(MapToolStroke& stroke) {
  const auto& [x, y, quarterX, quarterY] = stroke.point();
  stroke.paint(TilePainter::floodCells(stroke.map(), x, y, stroke.isRegionMode()), x, y);
  stroke.clearPreview();
}

void FloodFillMapTool::hover(MapToolStroke& stroke) {
  const auto& [x, y, quarterX, quarterY] = stroke.point();
  stroke.setPaintPreview(TilePainter::floodCells(stroke.map(), x, y, stroke.isRegionMode()), x, y);
}

std::string ShadowPenMapTool::name() const { return tr("Shadow Pen"); }
std::string ShadowPenMapTool::description() const { return tr("Adds or removes the shadows of walls, a quarter of a tile at a time."); }
std::string ShadowPenMapTool::fontIcon() const { return ICON_FA_PEN; }
std::string ShadowPenMapTool::undoText(bool) const { return tr("Draw Shadows"); }

void ShadowPenMapTool::begin(MapToolStroke& stroke) {
  const auto& point = stroke.point();
  m_adding = !stroke.painter().hasShadow(point.quarterX, point.quarterY);
  stroke.painter().setShadow(point.quarterX, point.quarterY, m_adding);
  stroke.clearPreview();
}

void ShadowPenMapTool::move(MapToolStroke& stroke) {
  for (const auto& [quarterX, quarterY] : TilePainter::lineCells(stroke.previous().quarterX, stroke.previous().quarterY, stroke.point().quarterX, stroke.point().quarterY)) {
    stroke.painter().setShadow(quarterX, quarterY, m_adding);
  }
}

void ShadowPenMapTool::hover(MapToolStroke& stroke) { stroke.setPreviewQuarters({{stroke.point().quarterX, stroke.point().quarterY}}); }

std::string EraserMapTool::name() const { return tr("Eraser"); }
std::string EraserMapTool::description() const { return tr("Erases the tiles where it's drawn, or the regions in region mode."); }
std::string EraserMapTool::fontIcon() const { return ICON_FA_ERASER; }
std::string EraserMapTool::undoText(const bool regionMode) const { return regionMode ? tr("Erase Regions") : tr("Erase Tiles"); }

void EraserMapTool::begin(MapToolStroke& stroke) {
  stroke.erase({{stroke.point().x, stroke.point().y}});
  stroke.clearPreview();
}

void EraserMapTool::move(MapToolStroke& stroke) { stroke.erase(strokeCells(stroke)); }

void EraserMapTool::hover(MapToolStroke& stroke) { stroke.setPreview({{stroke.point().x, stroke.point().y}}); }
