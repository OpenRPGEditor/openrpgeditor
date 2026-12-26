#ifndef RPGM_COMMAND_PAIRS_HPP
#define RPGM_COMMAND_PAIRS_HPP

#include "Database/EventCode.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace rpgm {
class CommandPairs {
public:
  enum class Role : std::uint8_t {
    Continuation,
    Branch,
    End,
  };

  struct Pair {
    EventCode parent;
    EventCode child;
    Role role;
  };

  static constexpr std::array REGISTRATIONS{
      Pair{.parent = EventCode::Show_Text, .child = EventCode::Next_Text, .role = Role::Continuation},
      Pair{.parent = EventCode::Show_Scrolling_Text, .child = EventCode::Next_Scrolling_Text, .role = Role::Continuation},
      Pair{.parent = EventCode::Comment, .child = EventCode::Next_Comment, .role = Role::Continuation},
      Pair{.parent = EventCode::Set_Movement_Route, .child = EventCode::Movement_Route_Step, .role = Role::Continuation},
      Pair{.parent = EventCode::Shop_Processing, .child = EventCode::Shop_Processing_Good, .role = Role::Continuation},
      Pair{.parent = EventCode::Script, .child = EventCode::Next_Script, .role = Role::Continuation},
      Pair{.parent = EventCode::Plugin_Command_del_MZ, .child = EventCode::Next_PluginMZ_Command, .role = Role::Continuation},
      Pair{.parent = EventCode::Show_Choices, .child = EventCode::When_Selected, .role = Role::Branch},
      Pair{.parent = EventCode::Show_Choices, .child = EventCode::When_Cancel, .role = Role::Branch},
      Pair{.parent = EventCode::Show_Choices, .child = EventCode::End_del_ShowChoices, .role = Role::End},
      Pair{.parent = EventCode::Conditional_Branch, .child = EventCode::Else, .role = Role::Branch},
      Pair{.parent = EventCode::Conditional_Branch, .child = EventCode::End, .role = Role::End},
      Pair{.parent = EventCode::Loop, .child = EventCode::Repeat_Above, .role = Role::End},
      Pair{.parent = EventCode::Battle_Processing, .child = EventCode::If_Win, .role = Role::Branch},
      Pair{.parent = EventCode::Battle_Processing, .child = EventCode::If_Escape, .role = Role::Branch},
      Pair{.parent = EventCode::Battle_Processing, .child = EventCode::If_Lose, .role = Role::Branch},
      Pair{.parent = EventCode::Battle_Processing, .child = EventCode::End_del_Battle_Processing, .role = Role::End},
  };

  [[nodiscard]] static constexpr std::optional<Pair> lookup(EventCode child) {
    for (const auto& pair : REGISTRATIONS) {
      if (pair.child == child) {
        return pair;
      }
    }

    return std::nullopt;
  }

  [[nodiscard]] static constexpr std::optional<EventCode> continuation(EventCode parent) {
    return childFor(parent, Role::Continuation);
  }

  [[nodiscard]] static constexpr std::optional<EventCode> end(EventCode parent) {
    return childFor(parent, Role::End);
  }

  [[nodiscard]] static constexpr bool separateEnd(EventCode code) {
    const auto pair = lookup(code);
    return (pair && pair->role == Role::Branch) || end(code).has_value();
  }

private:
  static constexpr std::optional<EventCode> childFor(EventCode parent, Role role) {
    for (const auto& pair : REGISTRATIONS) {
      if (pair.parent == parent && pair.role == role) {
        return pair.child;
      }
    }

    return std::nullopt;
  }
};

// Every child has one owner. Only branch headers can have siblings of the same role.
static_assert([] {
  for (const auto& pair : CommandPairs::REGISTRATIONS) {
    if (pair.parent == pair.child || pair.child == EventCode::Event_Dummy) {
      return false;
    }

    for (const auto& other : CommandPairs::REGISTRATIONS) {
      if (&pair == &other) {
        continue;
      }

      if (pair.child == other.child || (pair.parent == other.parent && pair.role == other.role && pair.role != CommandPairs::Role::Branch)) {
        return false;
      }
    }
  }

  return true;
}());
} // namespace rpgm
#endif
