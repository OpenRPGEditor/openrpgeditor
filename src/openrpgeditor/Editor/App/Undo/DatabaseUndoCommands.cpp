#include "Editor/App/Undo/DatabaseUndoCommands.hpp"

#include "Database/Database.hpp"
#include "Database/EditStamp.hpp"
#include "Database/MapInfos.hpp"
#include "Editor/App/MainWindow.hpp"
#include "Editor/App/Undo/UndoStack.hpp"

#include <imgui.h>
#include "orei18n.hpp"

MapListChangeCommand::MapListChangeCommand(std::string text, const int mapId, std::optional<MapInfo> before, std::optional<MapInfo> after)
: UndoCommand(std::move(text))
, m_mapId(mapId)
, m_before(std::move(before))
, m_after(std::move(after)) {}

std::optional<MapInfo> MapListChangeCommand::capture(const int mapId) {
  MapInfo* info = Database::instance()->mapInfos->map(mapId);
  if (!info) {
    return std::nullopt;
  }
  if (!info->mapLoaded()) {
    info->map(true);
  }
  return *info;
}

void MapListChangeCommand::apply(const std::optional<MapInfo>& info) const {
  auto& mapInfos = *Database::instance()->mapInfos;
  MainWindow* window = MainWindow::instance();
  if (info) {
    mapInfos.restoreMap(*info);
    return;
  }

  // The map is going away, the editor moves to its parent if it's showing it
  const MapInfo* current = mapInfos.map(m_mapId);
  const int parentId = current ? current->parentId() : 0;
  const bool wasCurrent = window && window->currentMapInfo() && window->currentMapInfo()->id() == m_mapId;
  mapInfos.deleteMap(m_mapId);
  if (wasCurrent) {
    if (MapInfo* parent = mapInfos.map(parentId)) {
      window->setMap(*parent);
    }
  }
}

MapTreeCommand::MapTreeCommand(std::string text, std::vector<Place> before, std::vector<Place> after)
: UndoCommand(std::move(text))
, m_before(std::move(before))
, m_after(std::move(after)) {}

std::vector<MapTreeCommand::Place> MapTreeCommand::capture() {
  std::vector<Place> places;
  for (const auto& info : Database::instance()->mapInfos->mapInfos()) {
    if (info && info->id() > 0) {
      places.push_back({info->id(), info->parentId(), info->order()});
    }
  }
  return places;
}

void MapTreeCommand::apply(const std::vector<Place>& places) {
  auto& mapInfos = *Database::instance()->mapInfos;
  for (const auto& [id, parentId, order] : places) {
    if (MapInfo* info = mapInfos.map(id)) {
      info->setParentId(parentId);
      info->setOrder(order);
    }
  }
  mapInfos.buildTree(true);
  mapInfos.rebuildOrdering();
  mapInfos.setModified();
}

DatabaseRecordCommand::DatabaseRecordCommand(const UndoRecord& record, nlohmann::ordered_json before, nlohmann::ordered_json after, DatabaseUndoTracker* tracker)
: UndoCommand(trFormat("Edit {}", record.name))
, m_key(record.key)
, m_restore(record.restore)
, m_before(std::move(before))
, m_after(std::move(after))
, m_tracker(tracker) {}

void DatabaseRecordCommand::apply(const nlohmann::ordered_json& json) const {
  m_restore(json);
  if (m_tracker) {
    m_tracker->setBaseline(m_key, json);
  }
}

void DatabaseUndoTracker::update(const std::optional<UndoRecord>& record, UndoStack& stack) {
  const bool editing = ImGui::IsAnyItemActive();
  if (!record || !m_record || record->key != m_record->key) {
    // Whatever was finished on the record that was being edited is kept before moving on to the next one
    if (m_record) {
      commit(stack);
    }
    m_record = record;
    m_baseline = record ? record->save() : nlohmann::ordered_json{};
    m_stamp = EditStamp::current();
    m_wasEditing = editing;
    return;
  }

  // An edit is finished once the widget it was made with lets go
  if (!editing) {
    commit(stack);
  }
  m_wasEditing = editing;
}

void DatabaseUndoTracker::commit(UndoStack& stack) {
  // Nothing has been edited anywhere since the record was last looked at, unless a widget just let go, which catches
  // edits that don't go through a setter
  if (EditStamp::current() == m_stamp && !m_wasEditing) {
    return;
  }
  m_stamp = EditStamp::current();
  auto current = m_record->save();
  if (current == m_baseline) {
    return;
  }
  stack.push(std::make_unique<DatabaseRecordCommand>(*m_record, std::move(m_baseline), current, this));
  m_baseline = std::move(current);
}

void DatabaseUndoTracker::setBaseline(const std::string& key, const nlohmann::ordered_json& json) {
  if (m_record && m_record->key == key) {
    m_baseline = json;
    m_stamp = EditStamp::current();
  }
}

void DatabaseUndoTracker::reset() {
  m_record.reset();
  m_baseline = nullptr;
}
