#include "Editor/Map/Commands/CommandController.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/CommandRows.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace editor {
void CommandController::saveSelection(Selection& selection) const {
  selection.focus = m_focus;
  selection.anchor = m_anchor;
  selection.range = m_range;
  if (selection.folded != m_folded) {
    selection.folded = m_folded;
  }

  if (selection.reversed != m_reversed) {
    selection.reversed = m_reversed;
  }
}

void CommandController::bind(CommandView& view, Json& list, int selected) {
  bind(view, list, Selection{.focus = selected});
}

void CommandController::bind(CommandView& view, Json& list, const Selection& selection) {
  m_viewDestroyed = view.destroyed.connectScoped([this](glacier::Object*) {
    m_document.onLineChanged({});
    m_viewDestroyed.disconnect();
  });

  m_document.onLineChanged([this, &view](int row) {
    const auto it = std::ranges::lower_bound(m_visible, row);
    if (it != m_visible.end() && *it == row) {
      view.setCommandText(static_cast<int>(it - m_visible.begin()), m_document.line(row).runs);
    }
  });

  m_folded = selection.folded;
  m_reversed = selection.reversed;
  m_document.load(list);
  display(view, list, selection.focus);

  // The saved range uses source rows. Folded commands can occupy several of them.
  if (selection.anchor >= 0 && selection.focus >= 0 && m_focus == selection.focus) {
    m_anchor = selection.anchor;
    highlightRange(view, selection.range);
  }
}

void CommandController::remapFolds(Result result, int delta, bool replacing) {
  const int boundary = result.selected + (replacing ? 1 : 0);
  std::set<int> updated;
  for (int row : m_folded) {
    if (result.movedFrom >= 0) {
      // A move rotates the selected rows and the intervening siblings.
      const int count = result.lastMoved - result.selected + 1;
      if (row >= result.movedFrom && row < result.movedFrom + count) {
        row += result.selected - result.movedFrom;
      } else if (row >= result.selected && row < result.movedFrom) {
        row += count;
      } else if (row >= result.movedFrom + count && row <= result.lastMoved) {
        row -= count;
      }
    } else if (row >= boundary) {
      if (row + delta < boundary) {
        continue;
      }

      row += delta;
    }

    updated.insert(row);
  }

  m_folded.swap(updated);
}

void CommandController::update(CommandView& view, Json& list, Result result, bool replacing) {
  const int previous = m_document.rows().rowCount();
  m_document.load(list);
  remapFolds(result, m_document.rows().rowCount() - previous, replacing);
  m_reversed.clear();
  const EventCommandEditor model(list);
  std::erase_if(m_folded, [&model](int row) {
    return model.foldEnd(row) <= row;
  });

  display(view, list, result.selected);
  if (result.lastMoved > result.selected && sourceRow(view.selectedRow()) == result.selected) {
    highlight(view, view.selectedRow(), {.first = result.selected, .last = result.lastMoved});
  }
}

void CommandController::toggle(CommandView& view, Json& list, int visual) {
  const int row = sourceRow(visual);
  if (row < 0 || EventCommandEditor(list).foldEnd(row) <= row) {
    return;
  }

  if (m_folded.erase(row) == 0) {
    m_folded.insert(row);
  }

  display(view, list, row);
}

void CommandController::reveal(CommandView& view, Json& list, int row) {
  const EventCommandEditor model(list);
  if (std::erase_if(m_folded, [&model, row](int start) {
        return start < row && model.foldEnd(start) >= row;
      }) != 0) {
    display(view, list, row);
    return;
  }

  const auto position = std::ranges::lower_bound(m_visible, row);
  select(model, view, static_cast<int>(position - m_visible.begin()));
}

void CommandController::display(CommandView& view, Json& list, int selected) {
  m_anchor = -1;
  m_focus = -1;
  m_owner = -1;
  m_movementStep = -1;
  m_range = {};
  m_visible.clear();
  view.reset();
  view.setHeaders({glacier::tr("Step"), glacier::tr("Command Operation")});
  view.setColumnAlignment(0, glacier::Alignment::Trailing);
  const auto& rows = m_document.rows();
  const EventCommandEditor model(list);
  std::vector<int> ends;
  int visual = 0;
  for (int row = 0; row < rows.rowCount(); ++row) {
    const auto& command = rows.at(row);
    const int end = model.foldEnd(row);
    const bool collapsed = end > row && m_folded.contains(row);
    if (row <= selected) {
      visual = static_cast<int>(m_visible.size());
    }

    m_visible.push_back(row);
    ends.push_back(collapsed ? row : end);
    const auto& line = m_document.line(row);
    view.append(line.step != 0 ? std::to_string(line.step) : std::string{}, end > row, collapsed, command.indent);
    view.setCommand(command.code, line.runs, ResourceManager::instance()->loadEditorTexture(commandIconPath(command.code)));
    if (collapsed) {
      row = end;
    }
  }

  view.setModel(rows, m_visible);
  for (int index = 0; std::cmp_less(index, m_visible.size()); ++index) {
    const int row = m_visible.at(index);
    const int end = ends.at(index);
    if (end <= row) {
      continue;
    }

    const auto next = std::ranges::upper_bound(m_visible, end);
    const bool separate = rpgm::CommandPairs::separateEnd(static_cast<EventCode>(rows.at(row).code));
    const int target = static_cast<int>(next - m_visible.begin()) - (separate ? 0 : 1);
    view.connectRows(index, glacier::util::min(static_cast<int>(m_visible.size()) - 1, target), rows.at(row).indent);
  }

  if (!m_visible.empty()) {
    select(model, view, visual);
  }
}
} // namespace editor
