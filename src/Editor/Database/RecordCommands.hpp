#ifndef ORE_RECORD_COMMANDS_HPP
#define ORE_RECORD_COMMANDS_HPP

#include "Editor/Database/RecordForm.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Map/Commands/CommandController.hpp"
#include "Editor/Map/Commands/CommandMenu.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace editor {
struct CommandHistory {
  std::string path;
  CommandController::Selection before;
  CommandController::Selection after;
};
} // namespace editor

namespace editor::record {
class RecordCommands {
  using Commit = std::function<bool(const Json&, std::shared_ptr<CommandHistory>)>;

public:
  RecordCommands(Selection& record, Form& layout, CommandView& view, glacier::Signal<std::string, int, bool>& signal)
  : m_selected(record)
  , m_form(layout)
  , m_requested(signal)
  , m_commands(view) {
    m_menu.requested.connect([this](CommandAction action) {
      invoke(action);
    });

    m_commands.setColumnsResizable(true);
    m_commands.foldRequested.connect([this](int row) {
      m_commandController.toggle(m_commands, m_snapshot, row);
    });
  }

  // Templates store their lists inside a serialized event or command field.
  void setTroopMembers(std::vector<std::string> names) {
    m_commandController.setTroopMembers(std::move(names));
  }

  void bindEncoded(std::string pointer, const Json& list, std::function<bool()> current, Commit apply) {
    m_decoded = &list;
    m_current = std::move(current);
    m_commit = std::move(apply);
    bind(std::move(pointer));
  }

  void bind(std::string pointer) {
    m_menu.closeMenus();
    m_key = std::move(pointer);
    readList();
    m_commandController.bind(m_commands, m_snapshot);
  }

  [[nodiscard]] int movementStep(int row) const {
    return m_commandController.movementStep(row);
  }

  [[nodiscard]] bool selectStep(int step) {
    const auto& list = listValue();
    if (step < 0 || !list.is_array() || std::cmp_greater_equal(step, list.size())) {
      return false;
    }

    m_commandController.reveal(m_commands, m_snapshot, step);
    focusCommands();
    return true;
  }

  [[nodiscard]] std::shared_ptr<CommandHistory> capture() const {
    auto history = std::make_shared<CommandHistory>();
    history->path = m_selected.path + "/" + m_key;
    m_commandController.saveSelection(history->before);
    return history;
  }

  void restore(const CommandHistory& history, bool redo) {
    // A filter or a different troop page may have hidden the original list.
    if (history.path == m_selected.path + "/" + m_key) {
      m_commandController.bind(m_commands, m_snapshot, redo ? history.after : history.before);
      focusCommands();
    }
  }

  void refreshCommand(int index, const std::shared_ptr<CommandHistory>& history, bool replacing = false) {
    readList();
    m_commandController.update(m_commands, m_snapshot, {.selected = index}, replacing);
    if (history) {
      m_commandController.saveSelection(history->after);
    }

    focusCommands();
  }

  [[nodiscard]] CommandMenu* openMenu() {
    return m_menu.openMenuIndex() >= 0 ? &m_menu : nullptr;
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 pointer) {
    using enum glacier::render::InputEventType;
    if (!m_commands.isEnabled() || !m_selected.value().is_object()) {
      return false;
    }

    if (CommandMenu::dispatch(m_menu, event)) {
      return true;
    }

    const bool keyboard = event.type == KeyMenu && m_commands.isFocused();
    if (keyboard || (event.type == MouseDown && event.button == 3 && m_commands.geometry().contains(pointer))) {
      const int visual = keyboard ? m_commands.selectedRow() : m_commands.rowAt(pointer);
      if (m_commandController.sourceRow(visual) < 0) {
        return false;
      }

      if (!keyboard) {
        focusCommands();
      }

      const EventCommandEditor model(m_snapshot);
      if (!m_commands.isRowSelected(visual)) {
        m_commandController.select(model, m_commands, visual);
      }

      m_menu.setLayoutDirection(m_commands.layoutDirection());
      m_menu.prepare(model, m_commandController, m_commandController.sourceRow(m_commands.selectedRow()));
      CommandMenu::popup(m_menu, event, m_commands.rowRect(visual), m_form.layout->geometry());
      return true;
    }

    if (m_commands.handleFold(event)) {
      return true;
    }

    if (m_commands.isFocused() && CommandController::navigation(event.type)) {
      m_commandController.navigate(EventCommandEditor(m_snapshot), m_commands, event);
      return true;
    }

    const auto click = [&] {
      const int visual = m_commands.rowAt(pointer);
      if (visual < 0) {
        return false;
      }

      m_commandController.select(EventCommandEditor(m_snapshot), m_commands, visual, event.shift, event.control, event.alt);
      if (event.clicks == 2 && !event.shift && !event.control && !event.alt) {
        invoke(CommandAction::Edit);
      }

      return true;
    };

    if (m_form.tableInput(m_commands, event, pointer, click)) {
      return true;
    }

    if (!m_commands.isFocused()) {
      return false;
    }

    if (event.type == KeyEnter) {
      invoke(CommandAction::Edit);
      return true;
    }

    if (const auto action = CommandController::shortcut(event)) {
      invoke(*action);
      return true;
    }

    return false;
  }

private:
  void focusCommands() {
    for (auto* widget : glacier::FocusChain(*m_form.layout).tabStops()) {
      widget->setFocused(widget == &m_commands);
    }
  }

  Selection& m_selected;
  Form& m_form;
  glacier::Signal<std::string, int, bool>& m_requested;
  CommandView& m_commands;
  std::string m_key;
  const Json* m_decoded{};
  std::function<bool()> m_current;
  Commit m_commit;

  [[nodiscard]] const Json& listValue() const {
    if (m_decoded != nullptr) {
      return *m_decoded;
    }

    return lookup(m_selected.value(), m_key);
  }

  CommandController m_commandController;
  CommandMenu m_menu;
  Json m_snapshot;

  DatabasePages::RecordWatch m_watch;

  void readList() {
    if (m_decoded == nullptr) {
      m_watch = m_selected.pages.watchList(m_selected.path + "/" + m_key);
    }

    m_snapshot = listValue();
  }

  void invoke(CommandAction action) {
    const int index = m_commandController.sourceRow(m_commands.selectedRow());
    if (index < 0 || !(m_current ? m_current() : m_watch.valid())) {
      return;
    }

    if (m_snapshot != listValue()) {
      bind(m_key);
      return;
    }

    if (action == CommandAction::Insert || action == CommandAction::Edit) {
      m_requested.emit(m_selected.path + "/" + m_key, index, action == CommandAction::Insert);
      return;
    }

    auto& list = m_snapshot;
    EventCommandEditor model(list);
    const int next = m_commandController.execute(model, index, action).selected;
    if (next >= 0) {
      const auto history = capture();
      const bool applied = m_commit ? m_commit(list, history) : m_selected.setCommands(m_key, std::move(list), history);
      if (applied) {
        refreshCommand(next, history);
      } else {
        bind(m_key);
        static_cast<void>(selectStep(index));
      }
    }
  }
};
} // namespace editor::record

#endif
