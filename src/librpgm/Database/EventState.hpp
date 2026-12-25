#pragma once

#include <tuple>

namespace rpgm {
// A map can be queried without creating an editor or graphics device.
struct EventState {
  int id{};
  int x{};
  int y{};
  int priority{1};
  bool through{};

  [[nodiscard]] auto order() const noexcept {
    return std::tuple{priority, y, id};
  }

  [[nodiscard]] bool occupies(int column, int row) const noexcept {
    return !through && x == column && y == row;
  }
};
} // namespace rpgm
