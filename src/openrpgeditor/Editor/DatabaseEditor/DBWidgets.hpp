#pragma once

#include "Database/Globals.hpp"

#include <imgui.h>
#include <magic_enum/magic_enum.hpp>
#include <orei18n.hpp>

#include <format>
#include <string>
#include <vector>

/**
 * Combos the database tabs share, so every type list and enum picks the same way.
 */
namespace DBWidgets {

/**
 * Picks an index into @p names, one of the type lists in System. Index 0 is shown as None, like the MV editor does.
 */
inline bool TypeCombo(const char* id, const std::vector<std::string>& names, int& value) {
  const auto nameOf = [&](const int index) -> std::string {
    if (index <= 0 || index >= static_cast<int>(names.size())) {
      return trNOOP("None");
    }
    return names[index];
  };

  bool changed = false;
  if (ImGui::BeginCombo(id, nameOf(value).c_str())) {
    for (int index = 0; index < static_cast<int>(names.size()); ++index) {
      const bool selected = value == index;
      if (ImGui::Selectable(std::format("{}##{}", nameOf(index), index).c_str(), selected) && !selected) {
        value = index;
        changed = true;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  return changed;
}

/**
 * Picks one of the values of the enum @p E, shown by their decoded names.
 */
template <typename E>
bool EnumCombo(const char* id, E& value) {
  bool changed = false;
  if (ImGui::BeginCombo(id, DecodeEnumName(value).c_str())) {
    for (const auto option : magic_enum::enum_values<E>()) {
      const bool selected = value == option;
      if (ImGui::Selectable(DecodeEnumName(option).c_str(), selected) && !selected) {
        value = option;
        changed = true;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  return changed;
}

} // namespace DBWidgets
