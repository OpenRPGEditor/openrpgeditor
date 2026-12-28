#ifndef ORE_EDITOR_GRAPHICS_FLASH_SCOPE_PRIV_HPP
#define ORE_EDITOR_GRAPHICS_FLASH_SCOPE_PRIV_HPP

#include "Database/Globals.hpp"
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <utility>

namespace editor {
// Sparse MV timings may carry only a sound. Never synthesize a flash for them.
[[nodiscard]] inline FlashScope flashScope(const nlohmann::ordered_json& value) {
  if (!value.is_number_integer() || value < std::to_underlying(FlashScope::None) || value > std::to_underlying(FlashScope::Hide_Target)) {
    return FlashScope::None;
  }

  return static_cast<FlashScope>(value.get<int>());
}
} // namespace editor

#endif
