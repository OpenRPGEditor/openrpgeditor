#pragma once

#include "Database/MapInfo.hpp"
#include "Editor/App/Undo/UndoCommand.hpp"
#include "Editor/App/Undo/UndoRecord.hpp"

#include <cstdint>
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

class DatabaseUndoTracker;
class UndoStack;

/**
 * A database record before and after an edit.
 */
class DatabaseRecordCommand final : public UndoCommand {
public:
  DatabaseRecordCommand(const UndoRecord& record, nlohmann::ordered_json before, nlohmann::ordered_json after, DatabaseUndoTracker* tracker);

  void undo() override { apply(m_before); }
  void redo() override { apply(m_after); }

private:
  void apply(const nlohmann::ordered_json& json) const;

  std::string m_key;
  std::function<void(const nlohmann::ordered_json&)> m_restore;
  nlohmann::ordered_json m_before;
  nlohmann::ordered_json m_after;
  DatabaseUndoTracker* m_tracker;
};

/**
 * Turns edits in the database editor into undo steps without the tabs having to record them.
 *
 * It keeps the record being edited as it was after the last step and, once an edit has finished, when nothing is being
 * typed in or dragged anymore, compares it with the record as it is. If they differ, that's a step. The record is only
 * saved again when something has been edited since, so an untouched record costs nothing.
 */
class DatabaseUndoTracker {
public:
  /**
   * Called every frame after the current tab has been drawn, with the record it's editing.
   */
  void update(const std::optional<UndoRecord>& record, UndoStack& stack);
  /**
   * Called by DatabaseRecordCommand after putting a record back, so that isn't taken for an edit.
   */
  void setBaseline(const std::string& key, const nlohmann::ordered_json& json);
  void reset();
  /**
   * Keeps whatever has been edited on the current record as a step now, rather than waiting for the next update().
   */
  void flush(UndoStack& stack) {
    if (m_record) {
      commit(stack);
    }
  }

private:
  void commit(UndoStack& stack);

  std::optional<UndoRecord> m_record;
  nlohmann::ordered_json m_baseline;
  std::uint64_t m_stamp{0};
  bool m_wasEditing{false};
};
