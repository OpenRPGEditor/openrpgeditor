#pragma once

#include "Database/Event.hpp"
#include "Database/Template.hpp"
#include "Editor/App/Undo/SnapshotHistory.hpp"
#include "Editor/Dialogs/IDialogController.hpp"
#include <memory>
class EVPage;
#include "Editor/Widgets/ObjectPicker.hpp"

#include <optional>
#include <vector>

struct MainWindow;
class MapEvent;

/**
 * The event editor, a root level dialog like the MV editor's EventEditor but not modal, so the map and other events can
 * be looked at and edited while it's open. Each event has an editor of its own.
 *
 * Like the event command dialogs, it edits a copy of the event, which is written back to the event when OK or Apply is
 * clicked and thrown away when the dialog is cancelled. The map keeps showing the event as it was until then.
 */
class EventEditor final : public ITypedDialogController<EventEditor> {
public:
  MapEvent& preview();
  bool isOpen() const override { return m_open; }
  void open();
  bool confirmed() const { return m_confirmed; }

  void accept() const {
    if (m_event) {
      m_event->acceptChanges();
    }
  }

  int getSelectedPage() const { return m_selectedPage; }

  std::tuple<bool, bool> draw() override;

  void drawLocalization();

private:
  void drawHeader();
  void drawPages();
  void drawTemplatePicker();
  // Writes the copy being edited back to the event
  void apply();
  // The undo history of the copy being edited: a snapshot after each change, keyed by the event serialized
  struct EditState {
    Event event;
    int selectedPage{0};
  };
  [[nodiscard]] std::string stateKey();
  void recordHistory();
  void undo();
  void redo();
  void restore(const EditState& state);
  void drawUndoButtons();
  Event& working() { return *m_working; }

public:
  explicit EventEditor(Event* event);
  Event* event() const { return m_event; }
  int id() const { return m_event->id(); }

private:
  Event* m_event{};
  std::vector<std::shared_ptr<EVPage>> m_pages;
  std::shared_ptr<MapEvent> m_preview;

private:
  std::optional<Event> m_working;
  SnapshotHistory<EditState> m_history;
  std::optional<TemplatePicker> m_templatePicker;

  std::string m_localizationInput;
  int m_localeLinesRequired{0};
  int m_maxLocaleLines{10};
  bool m_localeConfirm{false};
  bool m_choiceParsing{true};

  int m_selectedPage = 0;
  bool m_doSwap{false};
  int m_swapTarget{-1};
  int m_swapDestination{-1};
};
