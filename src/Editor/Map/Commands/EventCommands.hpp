#ifndef ORE_EVENT_COMMANDS_HPP
#define ORE_EVENT_COMMANDS_HPP

#include "Database/CommandSequence.hpp"

namespace editor {
class EventCommandEditor final : public rpgm::CommandSequence {
public:
  using CommandSequence::CommandSequence;

  // Returns the final hidden row. Keep separators and closing markers visible.
  [[nodiscard]] int foldEnd(int row) const;

  // The separator stays under the cursor while the clipboard addresses the
  // arm before it. Never include the next marker in that editable range.
  [[nodiscard]] Range previousArm(int row) const;

  // Alt alternates between the two partners of a marker. A label instead
  // brackets the commands up to the next label or end of its own scope.
  [[nodiscard]] Range partnerSelection(int row, bool reverse) const;

  [[nodiscard]] Range selection(int anchor, int row, bool whole = false) const;

private:
  [[nodiscard]] Range ownerBlock(int row) const;

  [[nodiscard]] int labelEnd(int row) const;
};
} // namespace editor

#endif
