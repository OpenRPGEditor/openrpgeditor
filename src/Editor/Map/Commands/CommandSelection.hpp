#ifndef ORE_COMMAND_SELECTION_HPP
#define ORE_COMMAND_SELECTION_HPP

#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <set>
#include <utility>
#include <vector>

namespace editor {
class CommandSelection {
public:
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
    return key == KeyLeft || key == KeyRight || key == KeyUp || key == KeyDown || key == KeyHome || key == KeyEnd;
  }

  void navigate(const EventCommandEditor& model, CommandView& view, const std::vector<int>& visible, const std::set<int>& folded, const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    if (visible.empty()) {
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

    m_focus = row;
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

private:
  std::set<int> m_reversed;
  int m_anchor = -1;
  int m_focus = -1;
  EventCommandEditor::Range m_range;
};
} // namespace editor

#endif
