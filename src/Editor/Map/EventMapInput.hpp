#ifndef ORE_EVENT_MAP_INPUT_HPP
#define ORE_EVENT_MAP_INPUT_HPP

#include "Editor/Map/MapViewport.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

namespace editor {
class EventMapInput {
public:
  int selected = 0;
  int cursorCell = -1;
  int dragRow = -1;
  glacier::Signal<int> eventSelected;
  glacier::Signal<> editRequested;

  bool pressEventTile(const glacier::render::InputEvent& event, const MapState& map, const MapViewport& viewport, float tile, bool allowDrag) {
    constexpr int primaryButton = 1;
    constexpr int doubleClick = 2;
    const glacier::Vec2 point{.x = event.x, .y = event.y};
    if (event.type != glacier::render::InputEventType::MouseDown || event.button != primaryButton || tile <= 0 || !viewport.view().contains(point)) {
      return false;
    }

    const auto local = point - viewport.origin();
    if (local.x < 0 || local.y < 0 || local.x >= tile * static_cast<float>(map.document.width) || local.y >= tile * static_cast<float>(map.document.height)) {
      return false;
    }

    const auto column = static_cast<int>(local.x / tile);
    const auto row = static_cast<int>(local.y / tile);
    cursorCell = (row * map.document.width) + column;
    selected = map.eventAt(column, row);
    dragRow = allowDrag && event.clicks < doubleClick ? selected : -1;
    eventSelected.emit(selected);
    if (event.clicks >= doubleClick) {
      editRequested.emit();
    }

    return true;
  }

  void activateEventTile() const {
    if (selected >= 0 || cursorCell >= 0) {
      editRequested.emit();
    }
  }
};
} // namespace editor

#endif
