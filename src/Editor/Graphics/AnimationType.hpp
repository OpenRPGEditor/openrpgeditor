#pragma once

#include <nlohmann/json.hpp>

namespace editor {
// Timeline actions store zero-based positions through frame 999999.
inline constexpr int MAX_CELL_FRAMES = 1'000'000;

enum class AnimationType {
  Unknown,
  Cells,
  Effekseer
};

// MZ selects the legacy player by the presence of frames, including an empty
// array. Projects can contain both kinds, so inspect each record independently.
inline AnimationType animationType(const nlohmann::ordered_json& animation) {
  if (!animation.is_object()) {
    return AnimationType::Unknown;
  }

  return animation.contains("frames") ? AnimationType::Cells : AnimationType::Effekseer;
}
} // namespace editor
