#pragma once

#include "Database/Event.hpp"
#include "Editor/App/Undo/UndoCommand.hpp"

#include <cstddef>
#include <nlohmann/json.hpp>

#include <optional>
#include <utility>
#include <vector>

class Map;

/**
 * Commands for a map's undo stack. They refer to the map by id and look it up when they run, so they still work after
 * the map has been closed and loaded again.
 */
namespace MapUndo {
/**
 * The map with @p mapId, loading it if it isn't loaded.
 */
Map* map(int mapId);
/**
 * Lets the map editor know the map changed underneath it, when it's showing that map. When @p eventsChanged the
 * selected event is deselected, since it may have been replaced or removed.
 */
void refresh(int mapId, bool eventsChanged = true);
/**
 * Selects the event with @p eventId on the map editor, scrolling to it, when it's showing the map with @p mapId, as an
 * event undo or redo brings back is the one being worked on.
 */
void select(int mapId, int eventId);
} // namespace MapUndo

/**
 * An event going from one state to another: created (from nothing), deleted (to nothing), pasted, cut or edited.
 */
class EventChangeCommand final : public UndoCommand {
public:
  EventChangeCommand(std::string text, int mapId, int eventId, std::optional<Event> before, std::optional<Event> after);

  void undo() override { apply(m_before); }
  void redo() override { apply(m_after); }

private:
  void apply(const std::optional<Event>& event) const;

  int m_mapId;
  int m_eventId;
  std::optional<Event> m_before;
  std::optional<Event> m_after;
};

/**
 * An event dragged to another tile.
 */
class EventMoveCommand final : public UndoCommand {
public:
  EventMoveCommand(int mapId, int eventId, int fromX, int fromY, int toX, int toY);

  void undo() override { apply(m_fromX, m_fromY); }
  void redo() override { apply(m_toX, m_toY); }

private:
  void apply(int x, int y) const;

  int m_mapId;
  int m_eventId;
  int m_fromX;
  int m_fromY;
  int m_toX;
  int m_toY;
};

/**
 * Every event replaced at once, for changes that renumber events, like inserting an event template where an event
 * already is.
 */
class EventsSnapshotCommand final : public UndoCommand {
public:
  EventsSnapshotCommand(std::string text, int mapId, std::vector<std::optional<Event>> before, std::vector<std::optional<Event>> after);

  void undo() override { apply(m_before); }
  void redo() override { apply(m_after); }

  /**
   * A copy of every event on @p map, for the before and after of an EventsSnapshotCommand.
   */
  static std::vector<std::optional<Event>> copyEvents(const Map& map);

private:
  void apply(const std::vector<std::optional<Event>>& events) const;

  int m_mapId;
  std::vector<std::optional<Event>> m_before;
  std::vector<std::optional<Event>> m_after;
};

/**
 * Tiles painted, erased or filled in one stroke: every tile that changed between the mouse going down and coming back
 * up.
 */
class TileChangeCommand final : public UndoCommand {
public:
  struct Change {
    std::size_t index;
    std::optional<int> before;
    std::optional<int> after;
  };

  TileChangeCommand(std::string text, int mapId, std::vector<Change> changes);

  /**
   * The tiles that differ between @p before and @p after, two copies of a map's data.
   */
  static std::vector<Change> diff(const std::vector<std::optional<int>>& before, const std::vector<std::optional<int>>& after);

  void undo() override { apply(false); }
  void redo() override { apply(true); }

private:
  void apply(bool after) const;

  int m_mapId;
  std::vector<Change> m_changes;
};

/**
 * The map properties dialog's changes: everything about the map but its events, including its size and so its tiles,
 * and the map's name in the map list.
 */
class MapPropertiesCommand final : public UndoCommand {
public:
  struct State {
    nlohmann::ordered_json map;
    std::string name;
  };

  MapPropertiesCommand(int mapId, State before, State after);

  /**
   * The properties of @p mapId as they are now.
   */
  static State capture(int mapId);

  void undo() override { apply(m_before); }
  void redo() override { apply(m_after); }

private:
  void apply(const State& state) const;

  int m_mapId;
  State m_before;
  State m_after;
};
