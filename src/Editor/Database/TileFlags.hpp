#pragma once

#include <cstdint>

namespace editor {
enum class Mode {
  Passage,
  Direction,
  Ladder,
  Bush,
  Counter,
  Damage,
  Terrain
};

constexpr int directionAt(float x, float y) {
  if (x < 1.f / 3) {
    return 2;
  }

  if (x > 2.f / 3) {
    return 4;
  }

  return y < 1.f / 3 ? 8 : y > 2.f / 3 ? 1 : 0;
}

constexpr std::uint16_t changeFlag(std::uint16_t flags, Mode mode, bool reverse, int direction = 0) {
  switch (mode) {
  case Mode::Passage: {
    const int state = flags & 16 ? 2 : (flags & 15) == 15 ? 1 : 0;
    constexpr int values[] = {0, 15, 16};
    return (flags & ~31) | values[(state + (reverse ? 2 : 1)) % 3];
  }
  case Mode::Direction:
    if (direction) {
      return flags ^ direction;
    }

    return (flags & 15) == 15 ? flags & ~15 : flags | 15;
  case Mode::Terrain:
    return (flags & 0xfff) | ((((flags >> 12) + (reverse ? 7 : 1)) % 8) << 12);
  default:
    return flags ^ (1 << (int(mode) + 3));
  }
}

constexpr int markerIndex(std::uint16_t flags, Mode mode) {
  switch (mode) {
  case Mode::Passage:
    return flags & 16 ? 8 : (flags & 15) == 15 ? 1 : 0;
  case Mode::Terrain:
    return 12 + ((flags >> 12) & 7);
  case Mode::Direction:
    return 3;
  default: {
    constexpr int indices[] = {2, 9, 10, 11};
    return flags & (1 << (int(mode) + 3)) ? indices[int(mode) - 2] : 3;
  }
  }
}
} // namespace editor
