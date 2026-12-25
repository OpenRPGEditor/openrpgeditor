#pragma once
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Map/RegionPolygon.hpp"
#include "glacier/Glacier.hpp"

namespace editor {
class RegionOverlay {
public:
  bool enabled{};
  bool isolate{};
  bool highlight{true};
  bool showNames{true};
  bool showIds{true};
  bool showOutlines{true};
  bool handle(const glacier::render::InputEvent& event, MapDocument& document, int brush, glacier::Rect view, glacier::Vec2 origin, float tile);
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme, const MapDocument& document, const RegionDefinitions& regions, int brush, glacier::Rect view, glacier::Vec2 origin,
             float tile);
  void cancel();

  [[nodiscard]] bool active() const {
    return moving() || reshaping() || selecting() || !m_points.empty();
  }

  [[nodiscard]] bool moving() const {
    return m_move.has_value();
  }

  [[nodiscard]] bool reshaping() const {
    return m_reshape.has_value();
  }

  [[nodiscard]] bool selecting() const {
    return m_selection.has_value();
  }

  [[nodiscard]] const RegionTranslation* selection() const {
    return m_selection ? &*m_selection : nullptr;
  }

  [[nodiscard]] const RegionReshape* reshape() const {
    return m_reshape ? &*m_reshape : nullptr;
  }

  [[nodiscard]] const RegionTranslation* translation() const {
    return m_move ? &*m_move : nullptr;
  }

  [[nodiscard]] std::span<const RegionPoint> points() const {
    return m_points;
  }

  [[nodiscard]] std::span<const RegionSpan> preview() const {
    return m_preview;
  }

  [[nodiscard]] const RegionPolygon& outlines() const {
    return m_outlines;
  }

private:
  void updatePreview(const MapDocument& document, std::optional<RegionPoint> cursor);

  struct Pip {
    size_t ring{}, vertex{};
    glacier::Vec2 point{};
    bool edge{};
  };

  void preparePips(const MapDocument& document, int brush);
  [[nodiscard]] const Pip* hitPip(float x, float y, float tile) const;
  bool handleSelection(const glacier::render::InputEvent& event, MapDocument& document, RegionPoint cell);
  RegionPolygon m_outlines;
  // Index the selected region by row so zoom and panning never retrace the map.
  std::vector<std::vector<Pip>> m_pips;
  int m_pipBrush{-1};
  std::optional<RegionReshape> m_reshape;
  std::optional<RegionTranslation> m_selection;
  std::optional<RegionPoint> m_selectionStart;
  RegionPoint m_selectionEnd{};
  std::optional<glacier::Vec2> m_hover;
  int m_candidate{-1};
  glacier::Vec2 m_press{};
  std::optional<RegionTranslation> m_move;
  std::vector<RegionPoint> m_points;
  std::optional<RegionPoint> m_cursor;
  std::vector<RegionSpan> m_preview;
};
} // namespace editor
