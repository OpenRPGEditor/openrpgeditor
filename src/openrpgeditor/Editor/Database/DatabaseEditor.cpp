#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/App/MainWindow.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Widgets/GroupBox.hpp"

#include "Editor/App/Managers/SettingsManager.hpp"
#include "Editor/Database/DBActorsTab.hpp"
#include "Editor/Database/DBAnimationsTab.hpp"
#include "Editor/Database/DBArmorsTab.hpp"
#include "Editor/Database/DBClassesTab.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/DBDocTab.hpp"
#include "Editor/Database/DBEnemiesTab.hpp"
#include "Editor/Database/DBGameConstantsTab.hpp"
#include "Editor/Database/DBItemsTab.hpp"
#include "Editor/Database/DBLocaleTab.hpp"
#include "Editor/Database/DBMappingsTab.hpp"
#include "Editor/Database/DBSkillsTab.hpp"
#include "Editor/Database/DBStatesTab.hpp"
#include "Editor/Database/DBSystemTab.hpp"
#include "Editor/Database/DBTemplatesTab.hpp"
#include "Editor/Database/DBTermsTab.hpp"
#include "Editor/Database/DBTilesetsTab.hpp"
#include "Editor/Database/DBTroopsTab.hpp"
#include "Editor/Database/DBTypesTab.hpp"
#include "Editor/Database/DBWeaponsTab.hpp"
#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "imgui.h"
#include "imgui_internal.h"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

DatabaseEditor* DatabaseEditor::m_instance = nullptr;

DatabaseEditor::DatabaseEditor() {
  m_instance = this;
  // Add Core tabs
  addTab(std::make_shared<DBActorsTab>());
  addTab(std::make_shared<DBClassesTab>());
  addTab(std::make_shared<DBSkillsTab>());
  addTab(std::make_shared<DBItemsTab>());
  addTab(std::make_shared<DBWeaponsTab>());
  addTab(std::make_shared<DBArmorsTab>());
  addTab(std::make_shared<DBEnemiesTab>());
  addTab(std::make_shared<DBTroopsTab>());
  addTab(std::make_shared<DBStatesTab>());
  addTab(std::make_shared<DBAnimationsTab>());
  addTab(std::make_shared<DBTilesetsTab>());
  addTab(std::make_shared<DBCommonEventsTab>());
  addTab(std::make_shared<DBSystemTab>());
  addTab(std::make_shared<DBTypesTab>());
  addTab(std::make_shared<DBTermsTab>());
  addTab(std::make_shared<DBGameConstantsTab>());
  addTab(std::make_shared<DBTemplatesTab>());
  addTab(std::make_shared<DBMappingsTab>());
  addTab(std::make_shared<DBDocTab>());
  addTab(std::make_shared<DBLocaleTab>());
}

DatabaseEditor::~DatabaseEditor() {
  if (m_instance == this) {
    m_instance = nullptr;
  }
}

std::vector<IDBEditorTab*> DatabaseEditor::tabs() const {
  std::vector<IDBEditorTab*> tabs;
  for (const auto& tab : m_editorTabs) {
    tabs.push_back(tab.get());
  }
#if !ORE_DISABLE_SCRIPTING
  for (IDBEditorTab* tab : EditorPluginManager::instance().databaseTabs()) {
    tabs.push_back(tab);
  }
#endif
  return tabs;
}

float DatabaseEditor::widestTabName() const {
  float width = 0;

  for (const IDBEditorTab* tab : tabs()) {
    const auto w = ImGui::CalcTextSize(tab->tabName().c_str()).x;
    width = std::max(w, width);
  }
  return std::max(ImGui::CalcTextSize("#").x * 5, width) + ImGui::GetScaledValue(15);
}

void DatabaseEditor::draw() {
  if (isReady() && !onReady.is_empty()) {
    emit_signal(onReady);
  } else if (!isReady()) {
    return;
  }

  if (!m_isOpen) {
    m_wasOpen = false;
    return;
  }
  // Cancel goes back to how the database was when the editor was opened
  if (!m_wasOpen) {
    m_wasOpen = true;
    m_restoreIndex = MainWindow::instance()->databaseUndoStack().index();
  }

  // A plugin's tab goes when the plugin does
  if (const auto all = tabs(); m_currentTab && std::ranges::find(all, m_currentTab) == all.end()) {
    m_currentTab = nullptr;
  }
  if (m_currentTab == nullptr && !m_editorTabs.empty()) {
    m_currentTab = m_editorTabs.front().get();
  }

  // The tabs scroll when the window is smaller than they are, so the window can be made small
  ImGui::SetNextWindowSizeConstraints(ImGui::GetScaledSize(480, 360), ImVec2{FLT_MAX, FLT_MAX});
  ImGui::SetNextWindowSize(ImGui::GetMainViewport()->Size / 2, ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5, 0.5});
  if (ImGui::Begin(std::format("{}###databaseeditor", trNOOP("Database")).c_str(), &m_isOpen)) {
    {
      // The tabs fill the window above the separator and buttons
      const float buttonsHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y + ImGui::GetScaledValue(1.5f);
      const ImVec2 contentSize = ImGui::GetContentRegionAvail() - ImVec2{0.f, buttonsHeight};
      ImGui::HBoxLayout mainLayout("##database_editor_main_layout", contentSize, 0);
      // Children given no height fill the window to its bottom, past the buttons, so both columns are given the height
      // above them
      ImGui::BeginChild("##orpg_database_editor_tab_buttons", ImVec2{widestTabName() + ImGui::GetStyle().ItemSpacing.x, contentSize.y}, 0, ImGuiWindowFlags_NoBackground);
      {
        drawCategoryHeaders();
        {
          ImGui::VBoxLayout tabLayout("##database_editor_tab_layout", ImGui::GetContentRegionAvail(), 0);
          tabLayout.addStretch(0.25f);
          // TODO: Add ability to re-sort tabs
          for (IDBEditorTab* tab : tabs()) {
            // If the tab is not ready we can simply ignore it for now
            if (!tab->isReady()) {
              continue;
            }

            // If the tab is uninitialized attempt to initialize and skip for now, this allows tabs to acquire their required data and set up their initial states
            if (!tab->isInitialized()) {
              tab->initialize();
              continue;
            }

            if (tab->isExperimental()) {
              ORE_DISABLE_EXPERIMENTAL_BEGIN();
            }

            if (ImGui::SelectableWithBorder(std::format("{}##{}", tab->tabName(), tab->tabId()).c_str(), m_currentTab == tab)) {
              m_currentTab = tab;
            }

            if (tab->isExperimental()) {
              ORE_DISABLE_EXPERIMENTAL_END();
            }
          }
          tabLayout.addStretch(0.75f);
        }
      }
      ImGui::EndChild();
      if (m_currentTab) {
        // The tab is laid out at its minimum size or larger, scrolling when the window is smaller than that: a record
        // tab scrolls its properties panel, so its list stays put, and any other tab scrolls as a whole. A tab without a
        // minimum of its own gets the room it had when the window couldn't be smaller than 800 by 720: that size less
        // the window's frame, title, tab list and buttons.
        const ImVec2 visible{ImGui::GetContentRegionAvail().x, contentSize.y};
        const ImVec2 fallback = ImGui::GetScaledSize(800, 720) - (ImGui::GetWindowSize() - visible);
        ImVec2 minimum = m_currentTab->minimumSize();
        minimum.x = minimum.x > 0.f ? minimum.x : fallback.x;
        minimum.y = minimum.y > 0.f ? minimum.y : fallback.y;
        if (m_currentTab->hasPropertiesPanel()) {
          DBWidgets::TabShortfall = ImMax(minimum - visible, ImVec2{0.f, 0.f});
          if (ImGui::BeginChild("##orpg_database_editor_tab", {0.f, contentSize.y}, 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            m_currentTab->draw();
          }
          ImGui::EndChild();
        } else {
          DBWidgets::TabShortfall = {0.f, 0.f};
          if (ImGui::BeginChild("##orpg_database_editor_tab", {0.f, contentSize.y}, 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_HorizontalScrollbar)) {
            // The contents don't scroll themselves, so the wheel scrolls the tab unless it's over a list that scrolls
            if (ImGui::BeginChild("##orpg_database_editor_tab_contents", ImMax(ImGui::GetContentRegionAvail(), minimum), 0,
                                  ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
              m_currentTab->draw();
            }
            ImGui::EndChild();
          }
          ImGui::EndChild();
        }
      }
      // Finished edits to the record the tab is showing become steps in the database's history
      m_undoTracker.update(m_currentTab ? m_currentTab->undoRecord() : std::nullopt, MainWindow::instance()->databaseUndoStack());
    }
    drawButtons();
  }

  ImGui::End();
}

void DatabaseEditor::drawButtons() {
  ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetScaledValue(1.5f));
  ImGui::HBoxLayout layout("##database_editor_buttons", {ImGui::GetContentRegionAvail().x, 0}, 0.f);
  layout.addStretch();
  const int button = ImGui::ButtonGroup("##database_editor_button_group", {trNOOP("OK"), trNOOP("Cancel"), trNOOP("Apply")});
  if (button < 0) {
    return;
  }

  UndoStack& stack = MainWindow::instance()->databaseUndoStack();
  // Finish the edit in progress so it's kept, or reverted with the rest
  m_undoTracker.flush(stack);
  if (button == 1) {
    // Back to the restore point, through the history either way
    while (stack.index() > m_restoreIndex && stack.canUndo()) {
      stack.undo();
    }
    while (stack.index() < m_restoreIndex && stack.canRedo()) {
      stack.redo();
    }
  }
  m_restoreIndex = stack.index();
  for (IDBEditorTab* tab : tabs()) {
    if (button == 1) {
      tab->onCancelled();
    } else {
      tab->onApplied();
    }
  }
  if (button != 2) {
    m_isOpen = false;
  }
}

void DatabaseEditor::drawCategoryHeaders() {
  // Narrows the tab's list, by a search or to the records under one of its category headers
  GroupBox group(trNOOP("Filter"), "##database_category_headers", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!m_currentTab->hasHeader()) {
      m_selectedHeaderIndex = -1;
    }

    if (m_filterByHeader) {
      if (ImGui::BeginCombo("##orpg_database_editor_header_list", m_selectedHeaderIndex == -1 ? "" : m_currentTab->objectName(m_currentTab->header(m_selectedHeaderIndex)).c_str())) {
        int index{0};
        char buf[1024];
        for (const int obj : m_currentTab->headers()) {
          strncpy(buf, m_currentTab->objectName(obj).c_str(), 1024);
          if (ImGui::Selectable(buf, m_selectedHeaderIndex == index)) {
            m_selectedHeaderIndex = index;
            m_currentTab->setHeaderRange(m_currentTab->header(m_selectedHeaderIndex),
                                         m_selectedHeaderIndex + 1 >= m_currentTab->headers().size() ? m_currentTab->getCount() + 1 : m_currentTab->header(m_selectedHeaderIndex + 1));
          }
          index++;
        }
        ImGui::EndCombo();
      }
    } else {
      ImGui::InputText("##orpg_database_editor_search_filter", &m_searchString);
    }
    ImGui::BeginDisabled(!m_currentTab->hasHeader());
    if (ImGui::Checkbox(std::format("{}##orpg_database_editor_filterbyheader_check", trNOOP("By header")).c_str(), &m_filterByHeader)) {
      if (m_filterByHeader) {
        m_selectedHeaderIndex = 0;
        m_currentTab->setHeaderRange(m_currentTab->header(m_selectedHeaderIndex), m_selectedHeaderIndex + 1 >= m_currentTab->headers().size() ? -1 : m_currentTab->header(m_selectedHeaderIndex + 1));
      } else {
        m_selectedHeaderIndex = -1;
      }
    }
    ImGui::EndDisabled();
  }
  group.end();
}