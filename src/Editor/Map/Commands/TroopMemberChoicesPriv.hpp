#pragma once

#include "Editor/Database/TroopLayout.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <vector>

namespace editor {
inline std::vector<std::string> troopMemberChoices(const std::vector<std::string>& names) {
  const auto count = std::max(names.size(), static_cast<std::size_t>(TroopLayout::MAX_MEMBERS));
  std::vector<std::string> labels;
  labels.reserve(count);
  for (std::size_t slot = 0; slot < count; ++slot) {
    if (slot < names.size() && !names.at(slot).empty()) {
      labels.push_back(std::format("#{} {}", slot + 1, names.at(slot)));
    } else {
      labels.push_back(std::format("#{}", slot + 1));
    }
  }

  return labels;
}
} // namespace editor
