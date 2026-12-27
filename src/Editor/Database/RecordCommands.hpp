#pragma once
#include "Database/CommandPairs.hpp"
#include "Database/CommandRows.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include <functional>
#include <set>
#include <utility>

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
  void bindEncoded(std::string pointer, const Json& list, std::function<bool(const Json&)> apply) {
    decoded = &list;
    commit = std::move(apply);
    bind(std::move(pointer));
  }

  void bind(std::string pointer) {
    key = std::move(pointer);
    folded.clear();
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
      commands->selectGroup(step);
    }

    return true;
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
        commands->selectGroup(next);
      }

      return true;
    }

    if (form.tableInput(*commands, event, pointer)) {
      if (event.type == MouseDown && event.button == 1) {
        commands->selectGroup(commands->selectedRow());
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

    if (event.type == KeyCopy || event.type == KeyCut || event.type == KeyPaste || event.type == KeyDelete) {
      editCommands(event.type);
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
      const bool separateEnd = rpgm::CommandPairs::separateEnd(static_cast<EventCode>(code));
      commands->connectRows(int(i), glacier::util::min(int(visible.size()) - 1, next - (separateEnd ? 0 : 1)), document.rows()[row].indent);
    }

    if (!visible.empty()) {
      commands->selectGroup(visual);
    }
  }

  void requestCommand() {
    const int row = commands->selectedRow();
    if (row >= 0 && size_t(row) < visible.size() && listValue().is_array() && size_t(visible[row]) < listValue().size()) {
      requested.emit(selected.path + "/" + key, visible[row]);
    }
  }

  void editCommands(glacier::render::InputEventType action) {
    using enum glacier::render::InputEventType;
    const int row = commands->selectedRow();
    if (row < 0 || std::cmp_greater_equal(row, visible.size())) {
      return;
    }

    const int index = visible.at(row);
    auto list = listValue();
    EventCommandEditor model(list);
    int next = -1;
    if (action == KeyPaste) {
      next = model.pasteFromClipboard(index);
    } else {
      const auto group = model.block(index);
      if ((action == KeyCopy || action == KeyCut) && !model.copyToClipboard(group)) {
        return;
      }

      if (action != KeyCopy && model.erase(group)) {
        next = group.first;
      }
    }

    if (next >= 0 && (commit ? commit(list) : selected.set(key, std::move(list)))) {
      folded.clear();
      showCommands(next);
    }
  }
};
} // namespace editor::record
