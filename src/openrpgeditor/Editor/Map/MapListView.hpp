#pragma once
#include "Editor/Map/NewMapDialog.hpp"
#include "Editor/App/Undo/DatabaseUndoCommands.hpp"

#include <optional>
#include <vector>

struct MainWindow;
struct MapInfos;
struct MapInfo;
struct MapListView {
  MapListView(MainWindow* parent)
  : m_parent(parent) {}

  void setMapInfos(MapInfos* mapInfos) { m_mapInfos = mapInfos; }

  void draw();

  MapInfo* currentMapInfo();
  const MapInfo* currentMapInfo() const;

  void reset() {
    m_mapInfos = nullptr;
    m_selectedMapId = -1;
  }

  void setCurrentMapId(int id, bool doExpand = false);

private:
  void recursiveExpandParents(MapInfo& in);
  void drawContextMenu(MapInfo& in);
  void recursiveDrawTree(MapInfo& in);
  void drawDeleteMessage();
  MainWindow* m_parent = nullptr;
  MapInfos* m_mapInfos = nullptr;
  NewMapDialog m_newMapDialog;
  int m_selectedMapId = -1;
  // Where every map was before one was dragged somewhere else, for the move's undo step
  std::optional<std::vector<MapTreeCommand::Place>> m_treeBefore;
  bool m_mapTreeStale{false};
  bool m_needsScroll{false};
  bool m_listMode{false};
  bool m_deleteMapRequested{false};
};
