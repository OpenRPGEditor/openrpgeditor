#include "Editor/Project/Git/GitController.hpp"
#include "Editor/Project/Git/GitPatch.hpp"
#include "Editor/Project/Git/GitRepository.hpp"
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor::git {
void GitController::setProject(std::filesystem::path root) {
  cancel();
  setHistory(false);
  m_patches = {};
  m_model.setProject(std::move(root));
}

void GitController::loadPatch(std::string_view text, std::string_view staged, std::string_view unstaged) {
  const auto& changes = m_model.state().changes;
  if (!m_history && m_row >= 0 && std::cmp_less(m_row, changes.size())) {
    const auto& file = changes.at(static_cast<std::size_t>(m_row));
    if (file.staged() && file.unstaged()) {
      m_patches = GitPatchSet::parse(text, staged, unstaged);
      return;
    }
  }

  m_patches = GitPatchSet::parse(text);
}

Actions GitController::actions(int row, std::string_view message) const {
  const auto& state = m_model.state();
  Actions result;
  result.refresh = !m_model.busy() && !confirming();
  result.enabled = result.refresh && state.available();
  if (!result.enabled || state.conflicts) {
    return result;
  }

  if (!m_history && row >= 0 && std::cmp_less(row, state.changes.size())) {
    const auto& file = state.changes.at(static_cast<std::size_t>(row));
    result.stage = file.unstaged();
    result.unstage = file.staged();
  }

  result.pull = state.tracking() && m_canPull && state.changes.empty() && !state.fetchUrl.empty();
  result.push = state.tracking() && !state.head.empty() && !state.pushUrl.empty();
  result.commit = !state.stagedState.empty() && message.find_first_not_of(" \t\r\n") != std::string_view::npos;
  return result;
}

bool GitController::request(Operation operation) {
  const auto allowed = actions(-1, {});
  if ((operation == Operation::Pull && allowed.pull) || (operation == Operation::Push && allowed.push)) {
    m_pending = operation;
    return true;
  }

  return false;
}

std::optional<Operation> GitController::confirm() {
  const auto pending = std::exchange(m_pending, std::nullopt);
  if (!pending || (*pending == Operation::Pull && (!m_canPull || !m_canPull()))) {
    return std::nullopt;
  }

  if (!m_model.start(*pending)) {
    return std::nullopt;
  }

  return pending;
}

bool GitController::start(Operation operation, int row, std::string_view message) {
  const auto allowed = actions(row, message);
  switch (operation) {
  case Operation::Pull:
  case Operation::Push:
    return false;
  case Operation::Refresh:
    return allowed.refresh && m_model.start(operation);
  case Operation::Stage:
    return allowed.stage && m_model.start(operation, row);
  case Operation::Unstage:
    return allowed.unstage && m_model.start(operation, row);
  case Operation::Commit:
    return allowed.commit && m_model.start(operation, -1, std::string(message));
  case Operation::Diff:
  case Operation::History:
    if (!allowed.enabled || row < 0 || (operation == Operation::History) != m_history || !m_model.start(operation, row)) {
      return false;
    }

    m_row = row;
    return true;
  }

  return false;
}
} // namespace editor::git
