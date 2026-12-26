#pragma once
#include "Database/CommandRows.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include <set>

namespace editor::record {
class RecordCommands {
public:
  RecordCommands(Selection& record, Form& layout, CommandView& view, glacier::Signal<std::string, int>& signal)
  : selected(record)
  , form(layout)
  , requested(signal)
  , commands(&view) {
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
  void bindEncoded(const Json& list, std::function<bool(const Json&)> apply) {
    decoded = &list;
    commit = std::move(apply);
    bind("commands");
  }

  void bind(std::string pointer) {
    key = std::move(pointer);
    folded.clear();
    showCommands(0);
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 pointer) {
    using enum glacier::render::InputEventType;
    if (!commands->isEnabled() || !selected.value().is_object()) {
      return false;
    }

    if (commands->handleFold(event)) {
      return true;
    }

    if (commands->isFocused() && (event.type == KeyDown || event.type == KeyUp)) {
      const int next = commands->adjacentRow(event.type == KeyDown ? 1 : -1);
      if (next >= 0 && next < commands->rowCount()) {
        commands->setSelectedRow(next);
        commands->scrollToRow(next);
      }

      return true;
    }

    if (form.tableInput(*commands, event, pointer)) {
      if (event.type == MouseDown && event.button == 1) {
        commands->setSelectedRow(commands->ownerRow(commands->selectedRow()));
      }

      if (event.type == MouseDown && event.clicks == 2 && commands->rowAt(pointer) >= 0) {
        requestCommand();
      }

      return true;
    }

    if (!commands->isFocused()) {
      return false;
    }

    if (event.type == KeyEnter) {
      requestCommand();
      return true;
    }

    if (event.type == KeyDelete) {
      removeCommand();
      return true;
    }

    return false;
  }

private:
  Selection& selected;
  Form& form;
  glacier::Signal<std::string, int>& requested;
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
  std::vector<int> visible;
  std::set<int> folded;

  void showCommands(int index) {
    commands->reset();
    commands->setHeaders({glacier::tr("Step"), glacier::tr("Command Operation")});
    visible.clear();
    auto list = listValue();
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
      const bool separateEnd = code == 111 || code == 411 || code == 112 || code == 102 || code == 402 || code == 403 || code == 301 || code == 601 || code == 602 || code == 603;
      commands->connectRows(int(i), glacier::util::min(int(visible.size()) - 1, next - (separateEnd ? 0 : 1)), document.rows()[row].indent);
    }

    if (!visible.empty()) {
      commands->setSelectedRow(commands->ownerRow(visual));
    }
  }

  void requestCommand() {
    const int row = commands->selectedRow();
    if (row >= 0 && size_t(row) < visible.size() && listValue().is_array() && size_t(visible[row]) < listValue().size()) {
      requested.emit(selected.path + "/" + key, visible[row]);
    }
  }

  void removeCommand() {
    auto list = listValue();
    const int row = commands->selectedRow();
    if (row < 0 || size_t(row) >= visible.size()) {
      return;
    }

    const int index = visible[row];
    EventCommandEditor model(list);
    if (model.erase(index) && (commit ? commit(list) : selected.set(key, std::move(list)))) {
      folded.clear();
      showCommands(index);
    }
  }
};
} // namespace editor::record
