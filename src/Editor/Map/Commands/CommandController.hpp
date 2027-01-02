#ifndef ORE_COMMAND_CONTROLLER_HPP
#define ORE_COMMAND_CONTROLLER_HPP

#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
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
    int movedFrom = -1;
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

      return {.selected = first, .lastMoved = first + (group.last - group.first), .movedFrom = group.first};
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

  using Json = EventCommandEditor::Json;

  void setTroopMembers(std::vector<std::string> names) {
    m_document.setTroopMembers(std::move(names));
  }

  void setEventContext(const Json* events, const Json& draft) {
    m_document.setEventContext(events, draft);
  }

  void refreshEventName(int id) {
    m_document.refreshEventName(id);
  }

  struct Selection {
    int focus{-1};
    int anchor{-1};
    EventCommandEditor::Range range;
    std::set<int> folded;
    std::set<int> reversed;
  };

  void saveSelection(Selection& selection) const;
  void bind(CommandView& view, Json& list, int selected = 0);
  void bind(CommandView& view, Json& list, const Selection& selection);
  void update(CommandView& view, Json& list, Result result, bool replacing = false);
  void toggle(CommandView& view, Json& list, int visual);
  void reveal(CommandView& view, Json& list, int row);

  [[nodiscard]] int movementStep(int owner) const {
    return owner == m_owner ? m_movementStep : -1;
  }

  [[nodiscard]] int sourceRow(int visual) const {
    return visual >= 0 && std::cmp_less(visual, m_visible.size()) ? m_visible.at(visual) : -1;
  }

  [[nodiscard]] EventCommandEditor::Range range(const EventCommandEditor& model, int row, bool removing = false) const {
    if (row != m_owner) {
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

  static bool navigation(const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    const auto key = event.type;
    if (key == KeyInput) {
      const auto modifiers = event.shift ? glacier::KeyModifier::Shift : glacier::KeyModifier::NoModifier;
      return event.matches(glacier::Key::PageDown, modifiers) || event.matches(glacier::Key::PageUp, modifiers);
    }

    return key == KeySelectAll || key == KeyLeft || key == KeyRight || key == KeyUp || key == KeyDown || key == KeyHome || key == KeyEnd;
  }

  void navigate(const EventCommandEditor& model, CommandView& view, const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    if (m_visible.empty()) {
      return;
    }

    if (event.type == KeySelectAll) {
      const auto all = model.allCommands();
      if (all.first >= 0) {
        m_anchor = all.first;
        highlight(view, 0, all);
      }

      return;
    }

    if (event.type == KeyLeft || event.type == KeyRight) {
      const int visual = view.selectedRow();
      if (visual >= 0 && std::cmp_less(visual, m_visible.size())) {
        const int row = m_visible.at(visual);
        if (model.foldEnd(row) > row && m_folded.contains(row) == (event.type == KeyRight)) {
          view.foldRequested.emit(visual);
        }
      }

      return;
    }

    const int last = static_cast<int>(m_visible.size()) - 1;
    const int current = view.selectedRow();
    int next = 0;
    if (event.type == KeyEnd) {
      next = last;
    } else if (event.type == KeyInput) {
      const bool down = event.key == glacier::Key::PageDown;
      if (current >= 0) {
        const int page = view.visibleRowCount();
        next = down ? current + glacier::util::min(page, last - current) : current - glacier::util::min(page, current);

        // A long message can fill the viewport. Page past its continuation rows.
        if (down && view.ownerRow(next) == current) {
          next = glacier::util::min(view.adjacentRow(1), last);
        }
      }
    } else if (event.type != KeyHome) {
      next = view.adjacentRow(event.type == KeyUp ? -1 : 1);
    }

    // End may focus the insertion row, but range selection stops at the last command.
    if (event.shift && next == last && (event.type == KeyEnd || (event.type == KeyInput && event.key == glacier::Key::PageDown)) && sourceRow(last) > model.allCommands().last) {
      next = glacier::util::max(current, last - 1);
    }

    select(model, view, glacier::util::clamp(next, 0, last), event.shift, event.control);
  }

  void select(const EventCommandEditor& model, CommandView& view, int visualRow, bool extend = false, bool whole = false, bool alt = false) {
    if (visualRow < 0 || std::cmp_greater_equal(visualRow, m_visible.size())) {
      return;
    }

    const int row = m_visible.at(view.ownerRow(visualRow));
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

    highlight(view, visualRow, range);
    if (visualRow != view.ownerRow(visualRow)) {
      m_movementStep = model.movementStep(sourceRow(visualRow));
    }
  }

private:
  void display(CommandView& view, Json& list, int selected);
  void remapFolds(Result result, int delta, bool replacing);

  CommandDocument m_document;
  glacier::ScopedConnection m_viewDestroyed;
  std::vector<int> m_visible;
  std::set<int> m_folded;

  void highlight(CommandView& view, int visualRow, EventCommandEditor::Range range) {
    m_movementStep = -1;
    // History follows the clicked line. Editing and clipboard operations target its group.
    m_focus = sourceRow(visualRow);
    m_owner = m_visible.at(view.ownerRow(visualRow));
    view.selectGroup(visualRow);
    highlightRange(view, range);
  }

  void highlightRange(CommandView& view, EventCommandEditor::Range range) {
    m_range = range;
    const auto first = std::ranges::lower_bound(m_visible, range.first);
    const auto end = std::ranges::upper_bound(m_visible, range.last);
    if (first < end) {
      view.setSelectionRange(static_cast<int>(first - m_visible.begin()), static_cast<int>(end - m_visible.begin()) - 1);
    } else {
      view.setSelectionRange(-1, -1);
    }
  }

  std::set<int> m_reversed;
  int m_anchor = -1;
  int m_focus = -1;
  int m_owner = -1;
  int m_movementStep = -1;
  EventCommandEditor::Range m_range;
};
} // namespace editor

#endif
