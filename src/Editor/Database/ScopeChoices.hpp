#pragma once

#include "Database/Globals.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <string>
#include <utility>
#include <vector>

namespace editor {
inline void populateScopes(glacier::ComboBox& combo, bool mz, int selected, std::vector<int>& ids) {
  std::vector<std::string> labels;
  ids.clear();
  const auto last = mz ? Scope::Everyone : Scope::The_User;
  for (const auto scope : magic_enum::enum_values<Scope>()) {
    if (scope > last) {
      break;
    }

    ids.push_back(magic_enum::enum_integer(scope));
    labels.push_back(DecodeEnumName(scope));
  }

  // Preserve an imported scope without offering it on unrelated records.
  int row = selected;
  if (selected < 0 || selected > magic_enum::enum_integer(last)) {
    row = static_cast<int>(ids.size());
    ids.push_back(selected);
    labels.push_back(std::format("#{}", selected));
  }

  combo.setItems(std::move(labels));
  combo.setCurrentIndex(row);
}
} // namespace editor
