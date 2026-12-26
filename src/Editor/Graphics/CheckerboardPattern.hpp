#ifndef ORE_CHECKERBOARD_PATTERN_HPP
#define ORE_CHECKERBOARD_PATTERN_HPP

#include "glacier/core/Types.hpp"
#include <cstdint>

namespace editor::checkerboard {
inline constexpr int SIZE = 16;
inline constexpr std::uint8_t GRAY = 220;
inline constexpr std::uint8_t WHITE = 255;

constexpr glacier::Color shade(std::uint8_t value) {
  const float channel = static_cast<float>(value) / 255.F;
  return glacier::Color::rgba(channel, channel, channel, 1.F);
}
} // namespace editor::checkerboard

#endif
