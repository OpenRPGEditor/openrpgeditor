#ifndef ORE_EVENT_COMMANDS_HPP
#define ORE_EVENT_COMMANDS_HPP

#include "Database/CommandSequence.hpp"
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace editor {
class EventCommandEditor final : public rpgm::CommandSequence {
public:
  using CommandSequence::CommandSequence;

  struct Target {
    Json command = Json::object();
    std::string dialogue;
    bool hasElse{};

    [[nodiscard]] bool inserting() const {
      return command.empty();
    }
  };

  [[nodiscard]] std::optional<Target> prepare(int row, bool insert = false) const;

  [[nodiscard]] bool copyToClipboard(Range selection) const;
  [[nodiscard]] int pasteFromClipboard(int before);

  // Returns the final hidden row. Keep separators and closing markers visible.
  [[nodiscard]] int foldEnd(int row) const;

  // The separator stays under the cursor while the clipboard addresses the
  // arm before it. Never include the next marker in that editable range.
  [[nodiscard]] Range previousArm(int row) const;

  // Alt alternates between the two partners of a marker. A label instead
  // brackets the commands up to the next label or end of its own scope.
  [[nodiscard]] Range partnerSelection(int row, bool reverse) const;

  [[nodiscard]] Range selection(int anchor, int row, bool whole = false) const;

  [[nodiscard]] std::optional<std::size_t> localeKeyCount() const;

  [[nodiscard]] std::string insertLocaleKeys(std::string_view input, const Json& locale);

private:
  struct LocaleTargets;
  bool collectLocaleTargets(LocaleTargets& targets) const;
  bool collectChoices(int row, LocaleTargets& targets) const;

  [[nodiscard]] Range ownerBlock(int row) const;

  [[nodiscard]] int labelEnd(int row) const;
};
} // namespace editor

#endif
