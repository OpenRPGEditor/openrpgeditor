#pragma once

#include "Utils/SignalSlot.hpp"

#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/App/Undo/DatabaseUndoCommands.hpp"

#include "Editor/Graphics/IconSheet.hpp"

struct MainWindow;
class DatabaseEditor {
public:
  DatabaseEditor();
  ~DatabaseEditor();
  void drawCategoryHeaders();
  void drawButtons();
  void draw();

  void open() { m_isOpen = true; }

  bool isReady() const {
    return std::ranges::all_of(m_editorTabs, [](const auto& v) { return v->isReady(); });
  }

  std::string& filterString() { return m_searchString; } // TODO: Search by string
  bool isFilteredByCategory() const { return m_filterByHeader && m_selectedHeaderIndex != -1; }

  bool isOpen() const { return m_isOpen; }
  [[nodiscard]] IDBEditorTab* getCurrentTab() const { return m_currentTab; }

  rpgmutils::signal<void()> onReady;

  void addTab(const std::shared_ptr<IDBEditorTab>& tab) { m_editorTabs.emplace_back(tab); }
  void removeTab(IDBEditorTab* tab) {
    if (const auto it = std::ranges::find_if(m_editorTabs, [&tab](const std::shared_ptr<IDBEditorTab>& other) { return other.get() == tab; }); it != m_editorTabs.end()) {
      m_editorTabs.erase(it);
    }
  }

  static DatabaseEditor* instance() { return m_instance; }

  float widestTabName() const;
  // The editor's own tabs, then those plugins added
  [[nodiscard]] std::vector<IDBEditorTab*> tabs() const;

private:
  static DatabaseEditor* m_instance;
  std::vector<std::shared_ptr<IDBEditorTab>> m_editorTabs;

  std::string m_searchString;
  bool m_filterByHeader{false};
  int m_selectedHeaderIndex{-1};
  std::vector<std::string> m_headers;

  IDBEditorTab* m_currentTab = nullptr;
  DatabaseUndoTracker m_undoTracker;
  bool m_isOpen{};
  bool m_wasOpen{false};
  // Where the database's history was when the editor was opened or last applied, which Cancel goes back to
  int m_restoreIndex{0};
};