#include "Editor/Undo/MapUndoCommands.hpp"

#include "Database/Database.hpp"
#include "Database/Map.hpp"
#include "Database/MapInfo.hpp"
#include "Editor/MainWindow.hpp"
#include "Editor/MapEditor.hpp"

#include <format>

namespace MapUndo {
Map* map(const int mapId) {
  MapInfo* info = Database::instance() ? Database::instance()->mapInfos->map(mapId) : nullptr;
  if (!info) {
    return nullptr;
  }
  if (!info->mapLoaded()) {
    // Loading synchronously finishes before map() returns, the map is there on the next call
    info->map(true);
  }
  return info->map();
}

void refresh(const int mapId) {
  MainWindow* window = MainWindow::instance();
  if (!window || !window->currentMapInfo() || window->currentMapInfo()->id() != mapId) {
    return;
  }
  // The selected event may have been replaced or removed
  window->mapEditor()->setSelectedEvent(nullptr);
  window->mapEditor()->refreshTiles();
}
} // namespace MapUndo

EventChangeCommand::EventChangeCommand(std::string text, const int mapId, const int eventId, std::optional<Event> before, std::optional<Event> after)
: UndoCommand(std::move(text))
, m_mapId(mapId)
, m_eventId(eventId)
, m_before(std::move(before))
, m_after(std::move(after)) {}

void EventChangeCommand::apply(const std::optional<Event>& event) const {
  if (Map* map = MapUndo::map(m_mapId)) {
    map->restoreEvent(m_eventId, event);
    MapUndo::refresh(m_mapId);
  }
}

EventMoveCommand::EventMoveCommand(const int mapId, const int eventId, const int fromX, const int fromY, const int toX, const int toY)
: UndoCommand(std::format("Move Event {:03}", eventId))
, m_mapId(mapId)
, m_eventId(eventId)
, m_fromX(fromX)
, m_fromY(fromY)
, m_toX(toX)
, m_toY(toY) {}

void EventMoveCommand::apply(const int x, const int y) const {
  Map* map = MapUndo::map(m_mapId);
  if (!map) {
    return;
  }
  if (Event* event = map->event(m_eventId)) {
    event->setX(x);
    event->setY(y);
  }
}
