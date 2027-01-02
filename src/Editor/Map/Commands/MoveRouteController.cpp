#include "Editor/Map/Commands/MoveRouteController.hpp"

#include <cstddef>
#include <optional>

namespace editor {
bool MoveRouteController::open(const Json& route, std::optional<int> initialTarget) {
  if (!draft.load(route, !initialTarget)) {
    return false;
  }

  m_original = draft.record();
  m_initialTarget = initialTarget;
  target = initialTarget.value_or(0);
  m_history.clear();
  m_current = 0;
  record({});
  return true;
}

void MoveRouteController::record(Selection selection) {
  constexpr std::size_t historyLimit = 128;
  if (!m_history.empty()) {
    auto& current = m_history.at(m_current);
    // Cursor movement and idle frames share the current snapshot.
    if (current.target == target && current.selection.start == selection.start && (m_recorded == draft.revision() || current.route == draft.record())) {
      m_recorded = draft.revision();
      current.selection = selection;
      return;
    }

    m_history.resize(m_current + 1);
    if (m_history.size() == historyLimit) {
      m_history.pop_front();
    }
  }

  // A preview start participates in undo but is never saved in the route.
  const bool modified = target != m_initialTarget.value_or(0) || draft.record() != m_original;
  m_history.push_back({.route = draft.record(), .selection = selection, .target = target, .modified = modified});
  m_current = m_history.size() - 1;
  m_recorded = draft.revision();
}

std::optional<MoveRouteController::Selection> MoveRouteController::restore(bool redo) {
  if (redo ? !canRedo() : !canUndo()) {
    return std::nullopt;
  }

  const auto index = redo ? m_current + 1 : m_current - 1;
  const auto& state = m_history.at(index);
  if (!draft.load(state.route, !m_initialTarget)) {
    return std::nullopt;
  }

  m_current = index;
  m_recorded = draft.revision();
  target = state.target;
  return state.selection;
}
} // namespace editor
