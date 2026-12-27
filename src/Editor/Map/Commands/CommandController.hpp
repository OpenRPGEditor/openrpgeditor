#ifndef ORE_COMMAND_CONTROLLER_HPP
#define ORE_COMMAND_CONTROLLER_HPP

#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace editor {
enum class CommandAction : std::uint8_t {
  Insert,
  Edit,
  Cut,
  Copy,
  Paste,
  Delete,
  Up,
  Down,
};

class CommandController {
public:
  struct Result {
    int selected = -1;
    int lastMoved = -1;
    bool copied{};
  };

  [[nodiscard]] static std::optional<CommandAction> shortcut(const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    if (event.type == KeyInput && event.matches(glacier::Key::Insert)) {
      return CommandAction::Insert;
    }

    switch (event.type) {
    case KeyCopy:
      return CommandAction::Copy;
    case KeyCut:
      return CommandAction::Cut;
    case KeyPaste:
      return CommandAction::Paste;
    case KeyDelete:
      return CommandAction::Delete;
    default:
      return std::nullopt;
    }
  }

  [[nodiscard]] Result execute(EventCommandEditor& model, int row, CommandAction action) const {
    using enum CommandAction;
    if (action == Paste) {
      return {.selected = model.pasteFromClipboard(row)};
    }

    if (action == Up || action == Down) {
      const auto focused = model.block(row);
      if (focused.first < 0) {
        return {};
      }

      // A single arm still moves with its opener and closing marker.
      const auto selection = range(model, row);
      const auto group = selection.first < focused.first || selection.last > focused.last ? model.editable(selection) : focused;
      if (group.first < 0) {
        return {};
      }

      int before = group.first - 1;
      if (action == Down) {
        const auto next = model.block(group.last + 1);
        if (next.first != group.last + 1) {
          return {};
        }

        before = next.last + 1;
      }

      const int first = model.move(group, before);
      if (first < 0) {
        return {};
      }

      return {.selected = first, .lastMoved = first + (group.last - group.first)};
    }

    Result result;
    const auto group = range(model, row, action == Cut || action == Delete);
    if (action == Copy || action == Cut) {
      result.copied = model.copyToClipboard(group);
      if (!result.copied || action == Copy) {
        return result;
      }
    }

    if (action == Delete || action == Cut) {
      const auto target = model.editable(group);
      if (model.erase(group)) {
        result.selected = target.first;
      }
    }

    return result;
  }

  void selectMoved(CommandView& view, const std::vector<int>& visible, Result result) {
    const auto first = std::ranges::lower_bound(visible, result.selected);
    if (first == visible.end() || *first != result.selected) {
      return;
    }

    m_anchor = result.selected;
    highlight(view, visible, static_cast<int>(first - visible.begin()), {.first = result.selected, .last = result.lastMoved});
  }

  void reset(bool keepFolds) {
    if (!keepFolds) {
      m_reversed.clear();
    }

    m_anchor = -1;
    m_focus = -1;
    m_range = {};
  }

  [[nodiscard]] EventCommandEditor::Range range(const EventCommandEditor& model, int row, bool removing = false) const {
    if (row != m_focus) {
      return model.block(row);
    }

    if (removing && m_range.first == row) {
      const auto block = model.block(row);
      if (block.first == row && m_range.last < block.last) {
        return block;
      }
    }

    return m_range;
  }

  static bool navigation(glacier::render::InputEventType key) {
    using enum glacier::render::InputEventType;
    return key == KeySelectAll || key == KeyLeft || key == KeyRight || key == KeyUp || key == KeyDown || key == KeyHome || key == KeyEnd;
  }

  void navigate(const EventCommandEditor& model, CommandView& view, const std::vector<int>& visible, const std::set<int>& folded, const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    if (visible.empty()) {
      return;
    }

    if (event.type == KeySelectAll) {
      const auto all = model.allCommands();
      if (all.first >= 0) {
        m_anchor = all.first;
        highlight(view, visible, 0, all);
      }

      return;
    }

    if (event.type == KeyLeft || event.type == KeyRight) {
      const int visual = view.selectedRow();
      if (visual >= 0 && std::cmp_less(visual, visible.size())) {
        const int row = visible.at(visual);
        if (model.foldEnd(row) > row && folded.contains(row) == (event.type == KeyRight)) {
          view.foldRequested.emit(visual);
        }
      }

      return;
    }

    const int last = static_cast<int>(visible.size()) - 1;
    int next = 0;
    if (event.type == KeyEnd) {
      next = last;
    } else if (event.type != KeyHome) {
      next = view.adjacentRow(event.type == KeyUp ? -1 : 1);
    }

    select(model, view, visible, glacier::util::clamp(next, 0, last), event.shift, event.control);
  }

  void select(const EventCommandEditor& model, CommandView& view, const std::vector<int>& visible, int visualRow, bool extend = false, bool whole = false, bool alt = false) {
    if (visualRow < 0 || std::cmp_greater_equal(visualRow, visible.size())) {
      return;
    }

    const int row = visible.at(view.ownerRow(visualRow));
    if (!extend || m_anchor < 0) {
      m_anchor = row;
    }

    const bool partner = alt && !whole;
    bool reverse = false;
    if (partner && model.previousArm(row).first >= 0) {
      reverse = m_reversed.erase(row) == 0;
      if (reverse) {
        m_reversed.insert(row);
      }
    }

    // Alt+Shift resolves a partner without replacing the Shift anchor.
    // The focused separator is highlighted independently from the editable arm.
    const auto range = partner ? model.partnerSelection(row, reverse) : model.selection(m_anchor, row, whole);
    if (extend && !alt && !whole && model.insertionPoint(row) && range.last != row) {
      return;
    }

    highlight(view, visible, visualRow, range);
  }

private:
  void highlight(CommandView& view, const std::vector<int>& visible, int visualRow, EventCommandEditor::Range range) {
    m_focus = visible.at(view.ownerRow(visualRow));
    m_range = range;
    view.selectGroup(visualRow);
    const auto first = std::ranges::lower_bound(visible, range.first);
    const auto end = std::ranges::upper_bound(visible, range.last);
    if (first < end) {
      view.setSelectionRange(static_cast<int>(first - visible.begin()), static_cast<int>(end - visible.begin()) - 1);
    } else {
      view.setSelectionRange(-1, -1);
    }
  }

  std::set<int> m_reversed;
  int m_anchor = -1;
  int m_focus = -1;
  EventCommandEditor::Range m_range;
};
} // namespace editor

#endif
