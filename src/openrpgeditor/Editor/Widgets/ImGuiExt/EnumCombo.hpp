#pragma once

#include "Database/Globals.hpp"

#include <imgui.h>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <initializer_list>
#include <type_traits>

namespace ImGui {
/**
 * A combo box of an enum's values, shown by their names, as DecodeEnumName gives them. Returns true when another value
 * is chosen.
 *
 * The box shows the selected value's name, or @p preview when it's given: an empty one for a value that doesn't apply.
 * The values in @p hidden aren't offered, like Direction::Retain where a direction must be given.
 */
template <typename Enum>
  requires std::is_enum_v<Enum>
bool EnumCombo(const char* id, Enum& value, const char* preview = nullptr, const std::initializer_list<Enum> hidden = {}) {
  bool chosen = false;
  if (BeginCombo(id, preview ? preview : DecodeEnumName(value).c_str())) {
    for (const Enum option : magic_enum::enum_values<Enum>()) {
      if (std::ranges::find(hidden, option) != hidden.end()) {
        continue;
      }
      const bool selected = option == value;
      // Picking the option that's already chosen isn't a change
      if (Selectable(DecodeEnumName(option).c_str(), selected) && !selected) {
        value = option;
        chosen = true;
      }
      if (selected) {
        SetItemDefaultFocus();
      }
    }
    EndCombo();
  }
  return chosen;
}

/**
 * The same, for an enum's value kept as an int.
 */
template <typename Enum>
  requires std::is_enum_v<Enum>
bool EnumCombo(const char* id, int& value, const char* preview = nullptr, const std::initializer_list<Enum> hidden = {}) {
  auto option = static_cast<Enum>(value);
  if (!EnumCombo(id, option, preview, hidden)) {
    return false;
  }
  value = static_cast<int>(option);
  return true;
}
} // namespace ImGui
