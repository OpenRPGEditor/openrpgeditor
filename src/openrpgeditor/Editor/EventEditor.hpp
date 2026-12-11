#pragma once

#include "Database/Event.hpp"
#include "Database/IEventEditor.hpp"
#include "Database/Template.hpp"
#include "Editor/CommonUI/IDialogController.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventEditor/EVPage.hpp"

#include <optional>
#include <vector>

struct MainWindow;

/**
 * The event editor, a root level dialog like the MV editor's EventEditor but not modal, so the map and other events can
 * be looked at and edited while it's open. Each event has an editor of its own.
 *
 * Like the event command dialogs, it edits a copy of the event, which is written back to the event when OK or Apply is
 * clicked and thrown away when the dialog is cancelled. The map keeps showing the event as it was until then.
 */
class EventEditor final : public IEventEditor, public ITypedDialogController<EventEditor> {
public:
  bool isOpen() const override { return m_open; }
  void open() override;
  bool confirmed() const override { return m_confirmed; }

  void accept() const override {
    if (m_event) {
      m_event->acceptChanges();
    }
  }

  int getSelectedPage() const override { return m_selectedPage; }

  std::tuple<bool, bool> draw() override;

  void drawLocalization();

private:
  void drawHeader();
  void drawPages();
  void drawTemplatePicker();
  // Writes the copy being edited back to the event
  void apply();
  Event& working() { return *m_working; }

protected:
  friend IEventEditor* IEventEditor::create(Event* ev);

  explicit EventEditor(Event* event);

  void eventPointerInvalidated() override {};

private:
  std::optional<Event> m_working;
  std::optional<TemplatePicker> m_templatePicker;

  std::string m_localizationInput;
  int m_localeLinesRequired{0};
  int m_maxLocaleLines{10};
  bool m_localeConfirm{false};
  bool m_choiceParsing{true};

  int m_selectedPage = 0;
  bool m_doSwap{false};
  bool m_hasFormat{false};
  int m_swapTarget{-1};
  int m_swapDestination{-1};
};
