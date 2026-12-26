#pragma once

#include <memory>
#include <vector>

namespace rpgm {
// A composite command's copy initially shares its continuation rows. Detach
// them through clone() so nested steps are copied too, preserving empty slots.
template <typename Row>
void cloneContinuations(std::vector<std::shared_ptr<Row>>& rows) {
  for (auto& row : rows) {
    if (row) {
      row = std::static_pointer_cast<Row>(row->clone());
    }
  }
}
} // namespace rpgm
