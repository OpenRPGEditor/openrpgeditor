#pragma once

#include "Database/Event.hpp"
#include "Editor/Undo/UndoCommand.hpp"

#include <optional>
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
 * Lets the map editor know the map changed underneath it, when it's showing that map.
 */
void refresh(int mapId);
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
