#include "Editor/App/Undo/MapUndoCommands.hpp"

#include "Database/Database.hpp"
#include "Database/Map.hpp"
#include "Database/MapInfo.hpp"
#include "Editor/App/MainWindow.hpp"
#include "Editor/Map/MapEditor.hpp"

#include <algorithm>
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

void refresh(const int mapId, const bool eventsChanged) {
  MainWindow* window = MainWindow::instance();
  if (!window || !window->currentMapInfo() || window->currentMapInfo()->id() != mapId) {
    return;
  }
  if (eventsChanged) {
    window->mapEditor()->setSelectedEvent(nullptr);
  }
  window->mapEditor()->refreshTiles();
}

void select(const int mapId, const int eventId) {
  MainWindow* window = MainWindow::instance();
  if (!window || !window->currentMapInfo() || window->currentMapInfo()->id() != mapId) {
    return;
  }
  if (Map* shown = map(mapId)) {
    window->mapEditor()->setSelectedEvent(shown->event(eventId));
  }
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
    // A deleted event brought back, or a new one made again, is selected, as it was when it was deleted or made
    if (event) {
      MapUndo::select(m_mapId, m_eventId);
    }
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

EventsSnapshotCommand::EventsSnapshotCommand(std::string text, const int mapId, std::vector<std::optional<Event>> before, std::vector<std::optional<Event>> after)
: UndoCommand(std::move(text))
, m_mapId(mapId)
, m_before(std::move(before))
, m_after(std::move(after)) {}

std::vector<std::optional<Event>> EventsSnapshotCommand::copyEvents(const Map& map) {
  std::vector<std::optional<Event>> events;
  events.reserve(map.events().size());
  for (const auto& event : map.events()) {
    events.emplace_back(event ? std::optional(event->clone()) : std::nullopt);
  }
  return events;
}

void EventsSnapshotCommand::apply(const std::vector<std::optional<Event>>& events) const {
  if (Map* map = MapUndo::map(m_mapId)) {
    map->restoreEvents(events);
    MapUndo::refresh(m_mapId);
  }
}

TileChangeCommand::TileChangeCommand(std::string text, const int mapId, std::vector<Change> changes)
: UndoCommand(std::move(text))
, m_mapId(mapId)
, m_changes(std::move(changes)) {}

std::vector<TileChangeCommand::Change> TileChangeCommand::diff(const std::vector<std::optional<int>>& before, const std::vector<std::optional<int>>& after) {
  std::vector<Change> changes;
  const std::size_t count = std::min(before.size(), after.size());
  for (std::size_t i = 0; i < count; ++i) {
    // An unset tile and tile 0 are both empty
    if (before[i].value_or(0) != after[i].value_or(0)) {
      changes.push_back({i, before[i], after[i]});
    }
  }
  return changes;
}

void TileChangeCommand::apply(const bool after) const {
  Map* map = MapUndo::map(m_mapId);
  if (!map) {
    return;
  }
  std::vector<std::pair<std::size_t, std::optional<int>>> tiles;
  tiles.reserve(m_changes.size());
  for (const auto& change : m_changes) {
    tiles.emplace_back(change.index, after ? change.after : change.before);
  }
  map->restoreTiles(tiles);
  MapUndo::refresh(m_mapId, false);
}

MapPropertiesCommand::MapPropertiesCommand(const int mapId, State before, State after)
: UndoCommand(std::format("Map Properties of {:03}", mapId))
, m_mapId(mapId)
, m_before(std::move(before))
, m_after(std::move(after)) {}

MapPropertiesCommand::State MapPropertiesCommand::capture(const int mapId) {
  State state;
  MapInfo* info = Database::instance()->mapInfos->map(mapId);
  if (!info) {
    return state;
  }
  state.name = info->name();
  if (const Map* map = MapUndo::map(mapId)) {
    state.map = *map;
    // Events are left as they are, they have commands of their own
    state.map.erase("events");
  }
  return state;
}

void MapPropertiesCommand::apply(const State& state) const {
  MapInfo* info = Database::instance()->mapInfos->map(m_mapId);
  Map* map = MapUndo::map(m_mapId);
  if (!info || !map) {
    return;
  }
  // Without "events" the map keeps the events it has
  from_json(state.map, *map);
  map->setModified();
  if (info->name() != state.name) {
    info->setName(state.name);
  }
  // The tileset, size or parallax may have changed, which the map editor sets up when a map is opened
  if (MainWindow* window = MainWindow::instance(); window && window->currentMapInfo() == info) {
    window->setMap(*info);
  }
}
