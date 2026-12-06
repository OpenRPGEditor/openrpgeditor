#include "Editor/Undo/DatabaseUndoCommands.hpp"

#include "Database/Database.hpp"
#include "Database/MapInfos.hpp"
#include "Editor/MainWindow.hpp"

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
