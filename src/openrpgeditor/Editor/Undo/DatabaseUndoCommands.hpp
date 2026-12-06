#pragma once

#include "Database/MapInfo.hpp"
#include "Editor/Undo/UndoCommand.hpp"

#include <optional>
#include <vector>

/**
 * Commands for the database's undo stack, which includes the map list.
 */

/**
 * A map added to or removed from the map list. The map info is kept with its map, so a deleted map comes back with
 * everything on it.
 */
class MapListChangeCommand final : public UndoCommand {
public:
  MapListChangeCommand(std::string text, int mapId, std::optional<MapInfo> before, std::optional<MapInfo> after);

  /**
   * A copy of map @p mapId's info with its map, loading the map if it has to.
   */
  static std::optional<MapInfo> capture(int mapId);

  void undo() override { apply(m_before); }
  void redo() override { apply(m_after); }

private:
  void apply(const std::optional<MapInfo>& info) const;

  int m_mapId;
  std::optional<MapInfo> m_before;
  std::optional<MapInfo> m_after;
};

/**
 * Maps moved around the map list: each map's parent and order.
 */
class MapTreeCommand final : public UndoCommand {
public:
  struct Place {
    int id;
    int parentId;
    int order;
  };

  MapTreeCommand(std::string text, std::vector<Place> before, std::vector<Place> after);

  /**
   * Where every map in the map list is now.
   */
  static std::vector<Place> capture();

  void undo() override { apply(m_before); }
  void redo() override { apply(m_after); }

private:
  static void apply(const std::vector<Place>& places);

  std::vector<Place> m_before;
  std::vector<Place> m_after;
};
