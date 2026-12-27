#ifndef ORE_MAP_PAINT_INPUT_HPP
#define ORE_MAP_PAINT_INPUT_HPP

#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/Tilemap/TilePainter.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include <array>
#include <cstddef>

namespace editor {
class MapPaintInput {
public:
  explicit MapPaintInput(std::array<MapDocument, 5>& layers)
  : painter(layers) {}

  TilePainter painter;
  bool shadowPen{};
  int shadowX{-1};
  int shadowY{-1};

  void cancel() {
    painter.cancel();
    m_button = 0;
    shadowX = -1;
    shadowY = -1;
  }

  void commit() {
    painter.commit();
    m_button = 0;
  }

  // A release outside the map ends the stroke at its last valid position.
  bool handle(const glacier::render::InputEvent& event, MapDocument::Tool tool, int index, int quarterX, int quarterY, const MapDocument& shadows) {
    using enum glacier::render::InputEventType;
    if (shadowPen) {
      shadowX = quarterX;
      shadowY = quarterY;
    }

    if (event.type == MouseDown && index >= 0 && !painter.editing()) {
      if (shadowPen && (event.button == 1 || event.button == 3)) {
        if (static_cast<std::size_t>(index) >= shadows.cells().size() || quarterX < 0 || quarterY < 0) {
          return false;
        }

        const unsigned bit = 1U << static_cast<unsigned>((2 * (quarterY % 2)) + (quarterX % 2));
        const bool erase = event.button == 3 || (shadows.cells().at(index) & bit) != 0;
        if (painter.beginShadow(quarterX, quarterY, erase)) {
          m_button = event.button;
          return true;
        }
      } else if (!shadowPen && event.button == 1 && painter.begin(index, tool, event.shift)) {
        m_button = event.button;
        return true;
      }
    }

    if (!painter.editing()) {
      return false;
    }

    const bool release = event.type == MouseUp && event.button == m_button;
    const bool lost = event.type == MouseMove && m_button == 1 && event.leftButtonHeld == false;
    if (!release && event.type != MouseMove) {
      return false;
    }

    const bool changed = !lost && (shadowPen ? painter.dragShadow(quarterX, quarterY) : painter.drag(index));
    if (release || lost) {
      commit();
    }

    return changed;
  }

private:
  int m_button{};
};
} // namespace editor

#endif
