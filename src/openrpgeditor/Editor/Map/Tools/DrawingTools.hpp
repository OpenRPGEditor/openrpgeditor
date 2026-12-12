#pragma once

#include "Editor/Map/Tools/IMapTool.hpp"

/**
 * The editor's own drawing tools. Their identifiers are their toolbar buttons' IDs, as saved in toolbar layouts.
 */

// Draws the selection where the cursor goes, its pattern lined up from where the stroke began
class PencilMapTool final : public IMapTool {
public:
  [[nodiscard]] std::string_view identifier() const override { return "draw.pencil"; }
  [[nodiscard]] std::string name() const override;
  [[nodiscard]] std::string description() const override;
  [[nodiscard]] std::string fontIcon() const override;

  void begin(MapToolStroke& stroke) override;
  void move(MapToolStroke& stroke) override;
};

// Draws a rectangle, or an ellipse, of the selection from where the stroke began to where it ends
class ShapeMapTool final : public IMapTool {
public:
  enum class Shape { Rectangle, Ellipse };
  explicit ShapeMapTool(const Shape shape)
  : m_shape(shape) {}

  [[nodiscard]] std::string_view identifier() const override { return m_shape == Shape::Rectangle ? "draw.rectangle" : "draw.ellipse"; }
  [[nodiscard]] std::string name() const override;
  [[nodiscard]] std::string description() const override;
  [[nodiscard]] std::string fontIcon() const override;

  void begin(MapToolStroke& stroke) override { move(stroke); }
  void move(MapToolStroke& stroke) override;
  void end(MapToolStroke& stroke) override;

private:
  [[nodiscard]] std::vector<TilePainter::Cell> cells(const MapToolStroke& stroke) const;
  Shape m_shape;
};

// Fills the area joined to where it's clicked that has the same tiles, or the same region
class FloodFillMapTool final : public IMapTool {
public:
  [[nodiscard]] std::string_view identifier() const override { return "draw.floodFill"; }
  [[nodiscard]] std::string name() const override;
  [[nodiscard]] std::string description() const override;
  [[nodiscard]] std::string fontIcon() const override;

  void begin(MapToolStroke& stroke) override;
  void hover(MapToolStroke& stroke) override;
};

// Adds or removes the shadows of walls a quarter of a tile at a time: adds them if the stroke began without one
class ShadowPenMapTool final : public IMapTool {
public:
  [[nodiscard]] std::string_view identifier() const override { return "draw.shadowPen"; }
  [[nodiscard]] std::string name() const override;
  [[nodiscard]] std::string description() const override;
  [[nodiscard]] std::string fontIcon() const override;
  [[nodiscard]] bool needsSelection() const override { return false; }
  [[nodiscard]] bool usesQuarters() const override { return true; }
  [[nodiscard]] std::string undoText(bool regionMode) const override;

  void begin(MapToolStroke& stroke) override;
  void move(MapToolStroke& stroke) override;
  void hover(MapToolStroke& stroke) override;

private:
  bool m_adding{true};
};

// Erases tiles where the cursor goes, or regions in region mode
class EraserMapTool final : public IMapTool {
public:
  [[nodiscard]] std::string_view identifier() const override { return "draw.eraser"; }
  [[nodiscard]] std::string name() const override;
  [[nodiscard]] std::string description() const override;
  [[nodiscard]] std::string fontIcon() const override;
  [[nodiscard]] bool needsSelection() const override { return false; }
  [[nodiscard]] std::string undoText(bool regionMode) const override;

  void begin(MapToolStroke& stroke) override;
  void move(MapToolStroke& stroke) override;
  void hover(MapToolStroke& stroke) override;
};
