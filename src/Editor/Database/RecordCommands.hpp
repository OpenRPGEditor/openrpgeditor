#pragma once
#include "Database/CommandPairs.hpp"
#include "Database/CommandRows.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Map/Commands/CommandController.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandMenu.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include <string>

#include <functional>
#include <set>
#include <utility>

namespace editor::record {
class RecordCommands {
public:
  RecordCommands(Selection& record, Form& layout, CommandView& view, glacier::Signal<std::string, int, bool>& signal)
  : selected(record)
  , form(layout)
  , m_requested(signal)
  , commands(&view) {
    m_menu.requested.connect([this](CommandAction action) {
      invoke(action);
    });

    commands->setColumnAlignment(0, glacier::Alignment::Trailing);
    commands->setColumnsResizable(true);
    commands->foldRequested.connect([this](int row) {
      if (row < 0 || size_t(row) >= visible.size()) {
        return;
      }

      const int index = visible[row];
      if (!folded.erase(index)) {
        folded.insert(index);
      }

      showCommands(index);
    });
  }

  // Templates store their lists inside a serialized event or command field.
  void bindEncoded(std::string pointer, const Json& list, std::function<bool(const Json&)> apply) {
    decoded = &list;
    commit = std::move(apply);
    bind(std::move(pointer));
  }

  void bind(std::string pointer) {
    m_menu.closeMenus();
    key = std::move(pointer);
    folded.clear();
    m_snapshot = listValue();
    m_commandController.reset(false);
    showCommands(0);
  }

  [[nodiscard]] bool selectStep(int step) {
    const auto& list = listValue();
    if (step < 0 || !list.is_array() || std::cmp_greater_equal(step, list.size())) {
      return false;
    }

    if (!folded.empty()) {
      folded.clear();
      showCommands(step);
    } else {
      m_commandController.select(EventCommandEditor(m_snapshot), *commands, visible, step);
    }

    return true;
  }

  void refreshCommand(int index) {
    m_snapshot = listValue();
    folded.clear();
    m_commandController.reset(false);
    showCommands(index);
    commands->setFocused(true);
  }

  [[nodiscard]] CommandMenu* openMenu() {
    return m_menu.openMenuIndex() >= 0 ? &m_menu : nullptr;
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 pointer) {
    using enum glacier::render::InputEventType;
    if (!commands->isEnabled() || !selected.value().is_object()) {
      return false;
    }

    if (CommandMenu::dispatch(m_menu, event)) {
      return true;
    }

    const bool keyboard = event.type == KeyMenu && commands->isFocused();
    if (keyboard || (event.type == MouseDown && event.button == 3 && commands->geometry().contains(pointer))) {
      const int visual = keyboard ? commands->selectedRow() : commands->rowAt(pointer);
      if (visual < 0 || std::cmp_greater_equal(visual, visible.size())) {
        return false;
      }

      if (!keyboard) {
        for (auto* widget : glacier::FocusChain(*form.layout).tabStops()) {
          widget->setFocused(widget == commands);
        }
      }

      const EventCommandEditor model(m_snapshot);
      if (!commands->isRowSelected(visual)) {
        m_commandController.select(model, *commands, visible, visual);
      }

      m_menu.setLayoutDirection(commands->layoutDirection());
      m_menu.prepare(model, m_commandController, visible.at(commands->selectedRow()));
      CommandMenu::popup(m_menu, event, commands->rowRect(visual), form.layout->geometry());
      return true;
    }

    if (commands->handleFold(event)) {
      return true;
    }

    if (commands->isFocused() && CommandController::navigation(event.type)) {
      m_commandController.navigate(EventCommandEditor(m_snapshot), *commands, visible, folded, event);
      return true;
    }

    const auto click = [&] {
      const int visual = commands->rowAt(pointer);
      if (visual < 0) {
        return false;
      }

      m_commandController.select(EventCommandEditor(m_snapshot), *commands, visible, visual, event.shift, event.control, event.alt);
      if (event.clicks == 2 && !event.shift && !event.control && !event.alt) {
        invoke(CommandAction::Edit);
      }

      return true;
    };

    if (form.tableInput(*commands, event, pointer, click)) {
      return true;
    }

    if (!commands->isFocused()) {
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
  Selection& selected;
  Form& form;
  glacier::Signal<std::string, int, bool>& m_requested;
  std::string key;
  const Json* decoded{};
  std::function<bool(const Json&)> commit;

  const Json& listValue() const {
    if (decoded) {
      return *decoded;
    }

    static const Json empty;
    const auto& object = selected.value();
    const auto path = Json::json_pointer("/" + key);
    return object.contains(path) ? object[path] : empty;
  }

  CommandView* commands{};
  CommandDocument document;
  CommandController m_commandController;
  CommandMenu m_menu;
  Json m_snapshot;
  std::vector<int> visible;
  std::set<int> folded;

  void showCommands(int index) {
    commands->reset();
    commands->setHeaders({glacier::tr("Step"), glacier::tr("Command Operation")});
    visible.clear();
    m_commandController.reset(true);
    auto& list = m_snapshot;
    if (!list.is_array()) {
      return;
    }

    document.load(list);
    EventCommandEditor model(list);
    int visual = 0;
    for (int i = 0; i < int(list.size()); ++i) {
      int end = model.foldEnd(i);
      bool collapsed = end > i && folded.contains(i);
      if (i <= index) {
        visual = int(visible.size());
      }

      visible.push_back(i);
      const auto& line = document.line(i);
      const int code = document.rows()[i].code;
      commands->append(line.step ? std::to_string(line.step) : std::string{}, end > i, collapsed, document.rows()[i].indent);
      commands->setCommand(code, line.runs, ResourceManager::instance()->loadEditorTexture(commandIconPath(code)));
      if (collapsed) {
        i = end;
      }
    }

    commands->setModel(document.rows(), visible);
    for (size_t i = 0; i < visible.size(); ++i) {
      const auto row = visible[i];
      int end = model.foldEnd(row);
      if (end <= row || folded.contains(row)) {
        continue;
      }

      int next = int(std::ranges::upper_bound(visible, end) - visible.begin());
      const int code = document.rows()[row].code;
      const bool separateEnd = rpgm::CommandPairs::separateEnd(static_cast<EventCode>(code));
      commands->connectRows(int(i), glacier::util::min(int(visible.size()) - 1, next - (separateEnd ? 0 : 1)), document.rows()[row].indent);
    }

    if (!visible.empty()) {
      m_commandController.select(model, *commands, visible, visual);
    }
  }

  void invoke(CommandAction action) {
    const int row = commands->selectedRow();
    if (row < 0 || std::cmp_greater_equal(row, visible.size())) {
      return;
    }

    const int index = visible.at(row);
    if (m_snapshot != listValue()) {
      bind(key);
      return;
    }

    if (action == CommandAction::Insert || action == CommandAction::Edit) {
      m_requested.emit(selected.path + "/" + key, index, action == CommandAction::Insert);
      return;
    }

    auto& list = m_snapshot;
    EventCommandEditor model(list);
    const int next = m_commandController.execute(model, index, action).selected;
    if (next >= 0) {
      const bool applied = commit ? commit(list) : selected.set(key, std::move(list));
      refreshCommand(applied ? next : index);
    }
  }
};
} // namespace editor::record
