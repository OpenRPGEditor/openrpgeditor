#pragma once
#include "Database/CommonEvents.hpp"
#include "Database/Database.hpp"
#include "Editor/Events/CommonEventPreviewer.hpp"
#include "Editor/Events/EventCommandEditor.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Database/IDBEditorTab.hpp"

#include "orei18n.hpp"

class DBCommonEventsTab final : public IDBCoreEditorTab<DBCommonEventsTab> {
public:
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_events->event(index)->name(); }
  int getCount() const override { return m_events->count(); }
  int getSelectedIndex() const { return m_selectedCommonEvent ? m_selectedCommonEvent->id() : 0; }

  [[nodiscard]] std::string tabName() const override { return tr("Common Events"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  [[nodiscard]] bool isReady() const override { return Database::instance()->system && Database::instance()->commonEvents; }

  void initialize() override {
    if (!isReady()) {
      return;
    }

    m_events = &Database::instance()->commonEvents.value();

    selectCommonEvent(m_events->event(1));

    for (const auto& cmn : m_events->events()) {
      if (cmn.has_value()) {
        if (hasUnicodeFormatting(cmn.value().name())) {
          m_headers.push_back(cmn.value().id());
        }
      }
    }
  }
  bool isInitialized() const override { return m_events; }

private:
  void drawList();
  void selectCommonEvent(CommonEvent* commonEvent);
  void drawGeneralSettings();

  CommonEvents* m_events = nullptr;
  CommonEvent* m_selectedCommonEvent{};
  RecordListBox m_eventList{trNOOP("Common Events"), "##orpg_commonevents_list"};
  EventCommandEditor m_commandEditor;
  std::optional<VariableSwitchPicker> picker;
  std::optional<CommonEventPreviewer> preview;

  std::string m_lastListFilterKey;
};