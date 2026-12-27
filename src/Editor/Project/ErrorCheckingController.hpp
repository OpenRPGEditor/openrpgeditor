#ifndef ORE_EDITOR_PROJECT_ERROR_CHECKING_CONTROLLER_HPP
#define ORE_EDITOR_PROJECT_ERROR_CHECKING_CONTROLLER_HPP

#include "Editor/Project/FilenameCheck.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
class ErrorCheckingController final {
public:
  struct Selection {
    int row{-1};
    std::optional<std::string> draft;
  };

  void reset() {
    m_pending.reset();
  }

  void remember(const FilenameCheck& check, int row, std::string_view replacement) {
    const auto& issues = check.issues();
    if (check.busy() || row < 0 || !std::cmp_less(row, issues.size())) {
      return;
    }

    const auto& issue = issues.at(static_cast<std::size_t>(row));
    m_pending = Draft{.issue = issue, .text = std::string(replacement)};
  }

  [[nodiscard]] Selection restore(const FilenameCheck& check, int previous) {
    const auto& issues = check.issues();
    if (issues.empty() || check.busy()) {
      if (!check.busy()) {
        reset();
      }

      return {.row = issues.empty() ? -1 : previous, .draft = {}};
    }

    const auto pending = std::exchange(m_pending, std::nullopt);
    if (pending) {
      const auto& original = pending->issue;
      const auto match = std::ranges::find_if(issues, [&](const FilenameCheck::Issue& issue) {
        return issue.file == original.file && issue.pointer == original.pointer && issue.current == original.current && issue.rename == original.rename;
      });
      if (match != issues.end()) {
        Selection selection{.row = static_cast<int>(match - issues.begin()), .draft = {}};
        if (match->editable && !match->rename && original.editable && pending->text != original.suggested) {
          selection.draft = pending->text;
        }

        return selection;
      }
    }

    return {.row = std::clamp(previous, 0, static_cast<int>(issues.size()) - 1), .draft = {}};
  }

  static void toggleRegistration(FilenameCheck& check, int row) {
    const auto& entries = check.candidates();
    if (check.busy() || row < 0 || !std::cmp_less(row, entries.size())) {
      return;
    }

    const auto extension = entries.at(static_cast<std::size_t>(row)).extension;
    const bool registered = check.registered(extension);
    check.setRegistered(extension, !registered);
    if (check.registered(extension) != registered) {
      check.rescan();
    }
  }

private:
  struct Draft {
    FilenameCheck::Issue issue;
    std::string text;
  };

  std::optional<Draft> m_pending;
};
} // namespace editor

#endif
