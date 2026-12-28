#pragma once

#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"

#include <span>

namespace editor {
[[nodiscard]] inline glacier::LineEdit* activeNumberEditor(std::span<glacier::SpinBox* const> fields) {
  for (auto* spin : fields) {
    if (spin == nullptr) {
      continue;
    }

    if (auto* field = spin->activeEditor(); field != nullptr && (field->canUndo() || field->canRedo())) {
      return field;
    }
  }

  return nullptr;
}
} // namespace editor
