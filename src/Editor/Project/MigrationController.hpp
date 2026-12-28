#ifndef ORE_EDITOR_PROJECT_MIGRATION_CONTROLLER_HPP
#define ORE_EDITOR_PROJECT_MIGRATION_CONTROLLER_HPP

#include "Editor/Project/ProjectMigration.hpp"
#include "glacier/core/LineDiff.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace editor {
class MigrationController final {
public:
  using Side = glacier::LineDiff::Side;

  struct Draft {
    std::reference_wrapper<const SettingsConflict> conflict;
    SettingsDecision decision;
    std::vector<std::optional<Side>> changes;
    int selected{};
    bool valid{true};
  };

  struct Summary {
    std::size_t unresolved{};
    const SettingsConflict* invalid{};

    [[nodiscard]] bool complete() const {
      return unresolved == 0 && invalid == nullptr;
    }
  };

  explicit MigrationController(std::span<const SettingsConflict> conflicts) {
    m_drafts.reserve(conflicts.size());
    for (const auto& conflict : conflicts) {
      m_drafts.push_back({.conflict = std::cref(conflict), .decision = {}, .changes = {}});
    }
  }

  [[nodiscard]] Summary summary() const {
    Summary result;
    for (const auto& draft : m_drafts) {
      if (draft.decision.choice == SettingsChoice::Cancel) {
        ++result.unresolved;
      }

      if (!draft.valid && result.invalid == nullptr) {
        result.invalid = &draft.conflict.get();
      }
    }

    return result;
  }

  [[nodiscard]] bool collect(std::span<SettingsDecision> decisions) const {
    if (decisions.size() != m_drafts.size() || !summary().complete()) {
      return false;
    }

    std::ranges::transform(m_drafts, decisions.begin(), &Draft::decision);
    return true;
  }

  void chooseAll(SettingsChoice choice) {
    for (auto& draft : m_drafts) {
      draft.valid = true;
      draft.decision = {.choice = choice, .backup = choice == SettingsChoice::UseCurrent, .combined = {}};
    }
  }

  [[nodiscard]] Draft& draft(int file) {
    return m_drafts.at(static_cast<std::size_t>(file));
  }

  [[nodiscard]] bool choose(int file, const glacier::LineDiff& difference, Side side, bool whole) {
    if (file < 0 || !std::cmp_less(file, m_drafts.size())) {
      return false;
    }

    auto& entry = draft(file);
    if (whole) {
      std::ranges::fill(entry.changes, side);
    } else {
      if (entry.selected < 0 || !std::cmp_less(entry.selected, entry.changes.size())) {
        return false;
      }

      entry.changes.at(static_cast<std::size_t>(entry.selected)) = side;
    }

    auto& decision = entry.decision;
    entry.valid = true;
    decision.combined.clear();
    decision.choice = SettingsChoice::Cancel;
    if (std::ranges::all_of(entry.changes, [side](const auto& value) {
          return value == side;
        })) {
      decision.choice = side == Side::Left ? SettingsChoice::UseCurrent : SettingsChoice::UsePrevious;
      return true;
    }

    std::vector<Side> choices;
    choices.reserve(entry.changes.size());
    for (const auto& value : entry.changes) {
      if (!value) {
        return true;
      }

      choices.push_back(*value);
    }

    decision.choice = SettingsChoice::Combine;
    decision.combined = difference.merged(choices);
    entry.valid = entry.conflict.get().validCombination(decision.combined);
    return true;
  }

private:
  std::vector<Draft> m_drafts;
};
} // namespace editor

#endif
