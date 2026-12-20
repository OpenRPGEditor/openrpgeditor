#pragma once

#include "glacier/core/Translation.hpp"

namespace editor {
// Keep a stable source key for a caption translated when it is displayed.
constexpr const char* trNoop(const char* source) noexcept {
  return source;
}
} // namespace editor
