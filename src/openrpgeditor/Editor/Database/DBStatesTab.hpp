#pragma once
#include "Database/Database.hpp"
#include "Database/States.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/TraitsEditor.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/IconSheet.hpp"

#include <optional>
#include "orei18n.hpp"

struct DBStatesTab final : IDBCoreEditorTab<DBStatesTab> {
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_states->state(index)->name(); }
  int getCount() const override { return m_states->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("States"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return !!Database::instance()->states; }
  bool isInitialized() const override { return m_states; }

  void initialize() override {
    if (!isReady()) {
      return;
    }
    m_states = &Database::instance()->states.value();
    selectState(m_states->state(1));
  }

private:
  void selectState(State* state);
  void drawGeneralSettings();
  void drawRemovalConditions();
  void drawMessages();

  States* m_states{};
  State* m_selectedState{};
  RecordListBox m_stateList{trNOOP("States"), "##orpg_states_list"};
  std::optional<CheckeredCompositeTexture> m_iconTexture;
  std::optional<IconSheet> m_iconSheet;
  TraitsEditor m_traitsEditor;
};