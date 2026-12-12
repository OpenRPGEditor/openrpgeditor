#include "Editor/Map/MapListView.hpp"
#include "Editor/App/Undo/DatabaseUndoCommands.hpp"

#include "Editor/App/Application.hpp"
#include "Database/MapInfos.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/App/MainWindow.hpp"

#include "imgui.h"

void MapListView::drawContextMenu(MapInfo& in) {
  if (ImGui::BeginPopupContextItem()) {
    // Ensure we have the right-clicked map selected
    if (m_selectedMapId != in.id()) {
      m_selectedMapId = in.id();
      m_parent->setMap(in);
    }
    if (ImGui::BeginMenu("State", in.id() != 0)) {

      if (!Database::instance()->config.mapStateList.contains(m_selectedMapId)) {
        Database::instance()->config.mapStateList.insert(std::make_pair(m_selectedMapId, MapStateType::None));
      }
      bool isChecked = Database::instance()->config.mapStateList.at(m_selectedMapId) == MapStateType::WorkInProgress;
      bool isChecked_2 = Database::instance()->config.mapStateList.at(m_selectedMapId) == MapStateType::LowPriority;
      if (ImGui::Checkbox("Work in Progress##orpg_mapview_toggle_wip", &isChecked)) {
        if (isChecked) {
          if (Database::instance()->config.mapStateList.contains(m_selectedMapId)) {
            Database::instance()->config.mapStateList.at(m_selectedMapId) = MapStateType::WorkInProgress;
          } else {
            Database::instance()->config.mapStateList.insert(std::make_pair(m_selectedMapId, MapStateType::WorkInProgress));
          }
        } else {
          if (Database::instance()->config.mapStateList.contains(m_selectedMapId)) {
            Database::instance()->config.mapStateList.at(m_selectedMapId) = MapStateType::None;
          } else {
            Database::instance()->config.mapStateList.insert(std::make_pair(m_selectedMapId, MapStateType::None));
          }
        }
      }
      if (ImGui::Checkbox("Low Priority##orpg_mapview_toggle_lowprio", &isChecked_2)) {
        if (isChecked_2) {
          if (Database::instance()->config.mapStateList.contains(m_selectedMapId)) {
            Database::instance()->config.mapStateList.at(m_selectedMapId) = MapStateType::LowPriority;
          } else {
            Database::instance()->config.mapStateList.insert(std::make_pair(m_selectedMapId, MapStateType::LowPriority));
          }
        } else {
          if (Database::instance()->config.mapStateList.contains(m_selectedMapId)) {
            Database::instance()->config.mapStateList.at(m_selectedMapId) = MapStateType::None;
          } else {
            Database::instance()->config.mapStateList.insert(std::make_pair(m_selectedMapId, MapStateType::None));
          }
        }
      }
      ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Edit...", nullptr, false, in.id() != 0)) {
      m_parent->openMapProperties(&in);
    }
    if (ImGui::MenuItem("New...")) {
      m_newMapDialog.setNewMapId(m_mapInfos->findFirstAvailableId());
      m_newMapDialog.setOpen(true);
    }

    if (ImGui::MenuItem("Load...", nullptr, false, in.id() != 0)) {
      // TODO: Inserts a map from templates?
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Copy", nullptr, false, in.id() != 0)) {
      // TODO: Map -> Clipboard
    }

    if (ImGui::MenuItem("Paste", nullptr, false, in.id() != 0)) {
      // TODO: Clipboard -> Map inserted
    }

    if (ImGui::MenuItem("Delete", nullptr, false, in.id() != 0)) {
      m_deleteMapRequested = true;
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Find...", nullptr, false, in.id() != 0)) {
      // TODO: Finds a map based on a string input
    }

    if (ImGui::MenuItem("Find Next", nullptr, false, in.id() != 0)) {
      // TODO: FInds the next map result based on a string input
    }

    if (ImGui::MenuItem("Find Previous", nullptr, false, in.id() != 0)) {
      // TODO: FInds the previous map result based on a string input
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Shift...", nullptr, false, in.id() != 0)) {
      // TODO: Moves the map position in directory
    }

    if (ImGui::MenuItem("Generate Dungeon...", nullptr, false, in.id() != 0)) {
      // ???
    }
    ImGui::EndPopup();
  }
}

static constexpr auto kDeleteMapId = "###DeleteMap"sv;
void MapListView::drawDeleteMessage() {
  if (m_selectedMapId <= 0) {
    return;
  }

  if (m_deleteMapRequested) {
    ImGui::OpenPopup(kDeleteMapId.data());
  }

  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->Size / 2, ImGuiCond_Appearing, {0.5f, 0.5f});
  if (ImGui::BeginPopupModal(std::format("{}{}", trNOOP("Delete Map?"), kDeleteMapId).c_str(), &m_deleteMapRequested, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
    {
      ImGui::VBoxLayout mainLayout("##delete_map_main_layout", {-1, -1}, 0.f);
      ImGui::TextUnformatted(trFormat("Are you sure you want to delete map {:03}?\nThis operation cannot be undone.", m_selectedMapId).c_str());
      mainLayout.addStretch();
      ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetDPIScaledValue(1.5f));
      {
        ImGui::HBoxLayout buttonLayout("##delete_map_button_layout", {-1, 0}, 0.f);
        buttonLayout.addStretch();
        if (const auto ret = ImGui::ButtonGroup("##delete_map_buttons", {trNOOP("OK"), trNOOP("Cancel")}); ret == 0) {
          const MapInfo* info = m_mapInfos->map(m_selectedMapId);
          const int deleteMap = m_selectedMapId;
          m_parent->setMap(*m_mapInfos->map(info->parentId()));
          ImGui::CloseCurrentPopup();
          auto before = MapListChangeCommand::capture(deleteMap);
          const std::string name = before ? before->name() : std::string{};
          m_mapInfos->deleteMap(deleteMap);
          m_parent->databaseUndoStack().push(std::make_unique<MapListChangeCommand>(trFormat("Delete Map {:03} {}", deleteMap, name), deleteMap, std::move(before), std::nullopt));
          m_deleteMapRequested = false;
        } else if (ret == 1) {
          m_deleteMapRequested = false;
          ImGui::CloseCurrentPopup();
        }
      }
    }
    ImGui::EndPopup();
  }
}
void MapListView::recursiveDrawTree(MapInfo& in) {
  const std::string id = ("#orpg_map_" + std::to_string(in.id()) + in.name());
  bool isStyle{false};
  if (Database::instance()->config.mapStateList.contains(in.id())) {
    if (Database::instance()->config.mapStateList.at(in.id()) == MapStateType::WorkInProgress) {
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1.0f, 0.0f, 0.0f, 1.0f});
      isStyle = true;
    }
    if (Database::instance()->config.mapStateList.at(in.id()) == MapStateType::LowPriority) {
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1.0f, 0.5f, 0.0f, 1.0f});
      isStyle = true;
    }
  }
  std::string nameStr = in.id() == 0 ? Database::instance()->system->gameTitle() : in.name();
  if (nameStr.empty()) {
    nameStr = in.name();
  }
  const bool open = ImGui::TreeNodeEx(id.c_str(),
                                      (in.expanded() ? ImGuiTreeNodeFlags_DefaultOpen : 0) | (in.children().empty() ? ImGuiTreeNodeFlags_Leaf : 0) |
                                          (m_selectedMapId == in.id() ? ImGuiTreeNodeFlags_Selected : 0) | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick,
                                      "%s", nameStr.c_str());
  if (isStyle) {
    ImGui::PopStyleColor();
  }
  if (m_selectedMapId == in.id() && m_needsScroll) {
    ImGui::SetScrollHereY();
    m_needsScroll = false;
  }

  if ((ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemFocused()) && m_selectedMapId != in.id()) {
    m_selectedMapId = in.id();
    m_parent->setMap(*m_mapInfos->map(in.id()));
  }

  if (ImGui::BeginDragDropSource()) {
    if (in.id() != 0) {
      const auto payload = m_mapInfos->map(in.id());
      ImGui::SetDragDropPayload("##orpg_dnd_mapinfo", payload, sizeof(uintptr_t));
      ImGui::Text("%s", payload->name().c_str());
    }
    ImGui::EndDragDropSource();
  }

  if (ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("##orpg_dnd_mapinfo")) {
      if (const auto* src = static_cast<MapInfo*>(payload->Data)) {
        // Recorded once the tree has been rebuilt with the map's new place
        if (!m_treeBefore) {
          m_treeBefore = MapTreeCommand::capture();
        }
        // Are we trying to put our parent into ourselves?
        if (in.parentId() != src->id()) {
          // Nope, we can just safely set the parent id without worry
          m_mapInfos->map(src->id())->setParentId(in.id());
        } else {
          // Yes, we have to swap parents, and assign the new parent
          m_mapInfos->map(in.id())->setParentId(m_mapInfos->map(src->id())->parentId());
          m_mapInfos->map(src->id())->setParentId(in.id());
        }
        /* Set ordering to force it at the end */
        if (!in.children().empty()) {
          m_mapInfos->map(src->id())->setOrder(in.children().back()->order() + 1);
        }
        m_mapTreeStale = true;
      }
    }
    ImGui::EndDragDropTarget();
  }
  drawContextMenu(in);

  if (open) {
    for (const auto& mapInfo : in.children()) {
      recursiveDrawTree(*mapInfo);
    }
  }

  if (ImGui::IsItemToggledOpen()) {
    in.setExpanded(!in.expanded());
  }
  if (open) {
    ImGui::TreePop();
  }
}
#define PRINT_MAP_ORDERING 0
#if PRINT_MAP_ORDERING
static bool orderingPrinted = false;
void recursivePrintOrdering(const MapInfo& in, const int indent) {
  std::cout << std::string(indent, '\t') + std::format("id {} name {} order {}", in.id(), in.name(), in.order()) << std::endl;
  for (auto& mapInfo : in.children()) {
    recursivePrintOrdering(*mapInfo, indent + 1);
  }
}
#endif

void MapListView::draw() {
  if (ImGui::Begin((tr("Maps") + "###maps").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar)) {
    if (ImGui::Checkbox(trNOOP("Display as list"), &m_listMode)) {
      m_needsScroll = true;
    }
    ImGui::BeginChild("##maplist");
    {
      if (m_mapInfos && !m_mapInfos->empty()) {
        if (!m_listMode) {
          recursiveDrawTree(m_mapInfos->root());
        } else {
          for (auto& mapInfo : m_mapInfos->mapInfos()) {
            if (!mapInfo || mapInfo->id() == 0) {
              continue;
            }

            if (ImGui::Selectable(std::format("{}##map{}", mapInfo->name(), mapInfo->id()).c_str(), m_selectedMapId == mapInfo->id())) {
              m_selectedMapId = mapInfo->id();
              m_parent->setMap(*mapInfo);
            }
            if (m_selectedMapId == mapInfo->id() && m_needsScroll) {
              ImGui::SetScrollHereY();
              m_needsScroll = false;
            }
            drawContextMenu(*mapInfo);
          }
        }
      }
    }
    ImGui::EndChild();

    if (const auto [closed, confirmed] = m_newMapDialog.draw(); closed) {
      if (confirmed) {
        auto* mapInfo = m_mapInfos->createMap(m_newMapDialog.newMapId(), m_newMapDialog.width(), m_newMapDialog.height(), m_selectedMapId);
        mapInfo->setName(m_newMapDialog.mapName());
        auto* map = mapInfo->map();
        map->setDisplayName(m_newMapDialog.displayName());
        map->setTilesetId(m_newMapDialog.tileset());
        map->setAutoplayBgm(m_newMapDialog.autoplayBgm());
        map->setBgm(m_newMapDialog.bgm());
        map->setAutoplayBgs(m_newMapDialog.autoplayBgs());
        map->setBgs(m_newMapDialog.bgs());
        map->setSpecifyBattleback(m_newMapDialog.specifyBattleback());
        map->setBattleback1Name(m_newMapDialog.battleback1());
        map->setBattleback2Name(m_newMapDialog.battleback2());
        map->setDisableDashing(m_newMapDialog.disableDashing());
        map->setParallaxName(m_newMapDialog.parallax());
        map->setParallaxLoopX(m_newMapDialog.parallaxLoopX());
        map->setParallaxSx(m_newMapDialog.parallaxSx());
        map->setParallaxLoopY(m_newMapDialog.parallaxLoopY());
        map->setParallaxSx(m_newMapDialog.parallaxSy());
        map->setParallaxShow(m_newMapDialog.parallaxShow());
        m_parent->databaseUndoStack().push(
            std::make_unique<MapListChangeCommand>(trFormat("New Map {:03} {}", mapInfo->id(), mapInfo->name()), mapInfo->id(), std::nullopt, MapListChangeCommand::capture(mapInfo->id())));
        m_parent->setMap(*mapInfo);
      }

      m_newMapDialog.accept();
    }
    drawDeleteMessage();
  }
  ImGui::End();

  if (m_mapInfos && m_mapTreeStale) {
    m_mapInfos->buildTree(true);
    m_mapInfos->rebuildOrdering();
    m_mapTreeStale = false;
    if (m_treeBefore) {
      m_mapInfos->setModified();
      m_parent->databaseUndoStack().push(std::make_unique<MapTreeCommand>(tr("Move Map"), std::move(*m_treeBefore), MapTreeCommand::capture()));
      m_treeBefore.reset();
    }
#if PRINT_MAP_ORDERING
    orderingPrinted = false;
#endif
  }

#if PRINT_MAP_ORDERING
  if (m_mapInfos && !orderingPrinted) {
    recursivePrintOrdering(m_mapInfos->root(), 0);
    orderingPrinted = true;
  }
#endif
}

void MapListView::recursiveExpandParents(MapInfo& in) {
  if (!in.expanded() && m_selectedMapId != in.id()) {
    in.setExpanded(true);
  }

  if (in.parentId() != 0) {
    recursiveExpandParents(*m_mapInfos->map(in.parentId()));
  }
}

void MapListView::setCurrentMapId(const int id, const bool doExpand) {
  if (id == m_selectedMapId) {
    return;
  }

  m_selectedMapId = id;

  if (doExpand && m_selectedMapId >= 0) {
    recursiveExpandParents(*m_mapInfos->map(m_selectedMapId));
  }
  m_needsScroll = true;
}

MapInfo* MapListView::currentMapInfo() { return m_mapInfos->map(m_selectedMapId); }
const MapInfo* MapListView::currentMapInfo() const { return m_mapInfos->map(m_selectedMapId); }