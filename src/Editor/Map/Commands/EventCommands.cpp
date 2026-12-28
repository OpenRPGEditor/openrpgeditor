#include "Editor/Map/Commands/EventCommands.hpp"

#include "Database/CommandRows.hpp"
#include "Database/EventCode.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include <algorithm>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <utility>

namespace editor {
std::optional<EventCommandEditor::Target> EventCommandEditor::prepare(int row, bool insert) const {
  if (row == 0 && size() == 0) {
    return Target{};
  }

  const int type = code(row);
  if (type < 0) {
    return std::nullopt;
  }

  if (insert || insertionPoint(row)) {
    return Target{};
  }

  if (generated(row)) {
    return std::nullopt;
  }

  Target target{.command = merged(row)};
  if (!target.command.is_object() || target.command.empty()) {
    return std::nullopt;
  }

  if (type == magic_enum::enum_integer(EventCode::Show_Text) || type == magic_enum::enum_integer(EventCode::Show_Scrolling_Text)) {
    auto text = messageText(row);
    if (!text) {
      return std::nullopt;
    }

    target.dialogue = std::move(*text);
  }

  target.hasElse = elseRow(row) >= 0;
  return target;
}

bool EventCommandEditor::copyToClipboard(Range selection) const {
  const auto commands = copy(selection);
  return !commands.empty() && ::ClipboardManager::instance().set(::ClipboardManager::Kind::EventCommand, commands);
}

int EventCommandEditor::pasteFromClipboard(int before) {
  const auto commands = ::ClipboardManager::instance().get(::ClipboardManager::Kind::EventCommand);
  if (!commands || !commands->is_array()) {
    return -1;
  }

  // Keep custom command codes and metadata. The model validates grouping
  // and adjusts indentation relative to the insertion point.
  for (const auto& command : *commands) {
    const auto args = command.find("parameters");
    if (args == command.end() || !args->is_array()) {
      return -1;
    }
  }

  return insert(before, *commands);
}

int EventCommandEditor::foldEnd(int row) const {
  if (row < 0 || row >= size() || code(row) <= 0) {
    return row;
  }

  if (code(row) == static_cast<int>(EventCode::Label)) {
    return labelEnd(row);
  }

  if (CommandRows::parentCode(code(row)) >= 0) {
    return row;
  }

  const auto whole = block(row);
  if (whole.first < 0 || row == whole.last) {
    return row;
  }

  if (endCode(code(whole.first)) == 0) {
    return row == whole.first ? whole.last : row;
  }

  if (row == whole.first && (code(row) == static_cast<int>(EventCode::Show_Choices) || code(row) == static_cast<int>(EventCode::Battle_Processing))) {
    return whole.last - 1;
  }

  int index = row + 1;
  while (index < whole.last && indent(index) > indent(row)) {
    ++index;
  }

  return index - 1;
}

EventCommandEditor::Range EventCommandEditor::previousArm(int row) const {
  const int type = code(row);
  if (type == static_cast<int>(EventCode::Label)) {
    for (int index = row - 1; index >= 0 && indent(index) >= indent(row); --index) {
      if (indent(index) != indent(row)) {
        continue;
      }

      if (code(index) == 0) {
        break;
      }

      if (code(index) == static_cast<int>(EventCode::Label)) {
        return {.first = index, .last = row - 1};
      }
    }
    return {};
  }
  if (type != static_cast<int>(EventCode::Else) && type != static_cast<int>(EventCode::When_Selected) && type != static_cast<int>(EventCode::When_Cancel)) {
    return {};
  }

  const auto owner = block(row);
  if (owner.first < 0) {
    return {};
  }

  for (int index = row - 1; index >= owner.first; --index) {
    if (indent(index) != indent(row)) {
      continue;
    }

    if (code(index) == static_cast<int>(EventCode::Conditional_Branch) || code(index) == static_cast<int>(EventCode::When_Selected) || code(index) == static_cast<int>(EventCode::When_Cancel)) {
      return arm(index);
    }

    break;
  }
  return {};
}

EventCommandEditor::Range EventCommandEditor::partnerSelection(int row, bool reverse) const {
  if (reverse) {
    const auto prior = previousArm(row);
    if (prior.first >= 0) {
      return prior;
    }
  }
  return code(row) == static_cast<int>(EventCode::Label) ? Range{.first = row, .last = labelEnd(row)} : arm(row);
}

EventCommandEditor::Range EventCommandEditor::selection(int anchor, int row, bool whole) const {
  auto current = arm(row);
  if (current.first < 0) {
    return {};
  }

  if (whole && code(row) > 0) {
    current = code(row) == static_cast<int>(EventCode::Label) ? Range{.first = row, .last = labelEnd(row)} : block(row);
  }

  if (anchor < 0 || anchor == row) {
    return current;
  }

  const auto start = arm(anchor);
  if (start.first < 0) {
    return current;
  }

  if (code(row) == 0 && (row > start.last || indent(row) > 0)) {
    return start;
  }

  const auto targetBlock = block(row);
  if (!whole && targetBlock.first >= 0 && (endCode(code(row)) != 0 || code(row) == static_cast<int>(EventCode::End))) {
    current = targetBlock;
  }

  // Shift stops at branch separators. An explicit whole-block selection
  // is the only way to extend a partial arm across its sibling.
  if (!whole) {
    for (int index = std::min(start.last, current.last) + 1; index < std::max(start.first, current.first); ++index) {
      const int marker = code(index);
      if (marker == static_cast<int>(EventCode::Else) || marker == static_cast<int>(EventCode::When_Selected) || marker == static_cast<int>(EventCode::When_Cancel) ||
          (marker >= static_cast<int>(EventCode::If_Win) && marker <= static_cast<int>(EventCode::If_Lose))) {
        return current;
      }
    }

    // A Shift gesture between children of distinct peer blocks must not
    // leave either opener or its closing marker behind.
    const auto source = ownerBlock(anchor);
    const auto target = ownerBlock(row);
    if (source.first >= 0 && target.first >= 0 && source.first != target.first) {
      if (indent(source.first) == indent(target.first)) {
        return {.first = std::min(source.first, target.first), .last = std::max(source.last, target.last)};
      }

      if (indent(anchor) != indent(row)) {
        return target;
      }
    }
    if (targetBlock.first >= 0 && (endCode(code(row)) != 0 || code(row) == static_cast<int>(EventCode::End))) {
      return targetBlock;
    }
  }
  Range range{.first = std::min(start.first, current.first), .last = std::max(start.last, current.last)};
  if (range.first == start.first && range.last == start.last) {
    return start;
  }

  if (range.first == current.first && range.last == current.last) {
    return current;
  }

  // When crossing from one arm to another include the shared opener and
  // closer. Skip complete subtrees to avoid rescanning every inner row.
  for (int index = range.first; index <= range.last;) {
    if (code(index) == 0) {
      ++index;
      continue;
    }
    const auto span = block(index);
    if (span.first < 0) {
      return {};
    }

    range.first = std::min(range.first, span.first);
    range.last = std::max(range.last, span.last);
    index = span.last + 1;
  }
  return range;
}

EventCommandEditor::Range EventCommandEditor::ownerBlock(int row) const {
  if (endCode(code(row)) != 0 || generated(row)) {
    return block(row);
  }

  const int level = indent(row);
  if (level <= 0) {
    return {};
  }

  for (int index = row - 1; index >= 0; --index) {
    if (indent(index) >= level) {
      continue;
    }

    if (endCode(code(index)) == 0 && !generated(index)) {
      return {};
    }

    const auto span = block(index);
    return span.last >= row ? span : Range{};
  }
  return {};
}

int EventCommandEditor::labelEnd(int row) const {
  int next = row + 1;
  while (next < size() && indent(next) >= indent(row)) {
    if (indent(next) == indent(row) && (code(next) == static_cast<int>(EventCode::Label) || code(next) == 0)) {
      break;
    }

    ++next;
  }
  return next - 1;
}

} // namespace editor
