#pragma once

#include "Database/EventState.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

namespace rpgm {
struct RouteCommand {
  int code{};
  int value{};
};

struct EventMotion {
  int type{};
  int speed{3};
  int frequency{3};
  int direction{2};
  bool fixed{};
  bool repeat{};
  bool skip{};
  bool through{};
  bool walking{true};
  bool stepping{};
  std::vector<RouteCommand> route;
  int x{};
  int y{};
  float realX{};
  float realY{};

  void start(const EventState& event) {
    x = event.x;
    y = event.y;
    realX = float(x);
    realY = float(y);
    through = event.through;
    m_index = 0;
    m_wait = m_idle = 0;
    m_seed = unsigned(event.id) + 1;
  }

  [[nodiscard]] bool moving() const {
    return realX != x || realY != y;
  }

  template <typename CanMove>
  void tick(CanMove canMove, int playerX, int playerY) {
    if (moving()) {
      advance();
      return;
    }

    if (!type) {
      return;
    }

    if (m_wait > 0) {
      --m_wait;
      return;
    }

    if (++m_idle <= 30 * (5 - frequency)) {
      return;
    }

    int code = type == 1 ? 9 : 10;
    int value = 0;
    if (type == 3) {
      if (route.empty()) {
        return;
      }

      if (m_index >= route.size() || route[m_index].code == 0) {
        if (!repeat) {
          return;
        }

        m_index = 0;
      }

      code = route[m_index].code;
      value = route[m_index].value;
    }

    bool success = true;
    if (code >= 1 && code <= 13) {
      int dx = 0;
      int dy = 0;
      if (code <= 8) {
        constexpr std::array xs{0, 0, -1, 1, 0, -1, 1, -1, 1};
        constexpr std::array ys{0, 1, 0, 0, -1, 1, 1, -1, -1};
        dx = xs[code];
        dy = ys[code];
      } else if ((code == 10 || code == 11) && playerX >= 0) {
        const int sign = code == 10 ? 1 : -1;
        if (std::abs(playerX - x) > std::abs(playerY - y)) {
          dx = (playerX > x ? 1 : -1) * sign;
        } else if (playerY != y) {
          dy = (playerY > y ? 1 : -1) * sign;
        }
      } else {
        m_seed = m_seed * 1664525u + 1013904223u;
        const int facing = code == 12 ? direction : code == 13 ? 10 - direction : 2 + int(m_seed >> 30) * 2;
        dx = (facing == 6) - (facing == 4);
        dy = (facing == 2) - (facing == 8);
      }

      if (!fixed && code != 13) {
        direction = dx ? (dx > 0 ? 6 : 4) : (dy > 0 ? 2 : 8);
      }

      success = (dx || dy) && canMove(dx, dy);
      m_idle = 0;
      if (success) {
        x += dx;
        y += dy;
        advance();
      }
    } else if (code == 15) {
      m_wait = std::clamp(value, 1, 36000) - 1;
    } else if (code >= 16 && code <= 19 && !fixed) {
      direction = (code - 15) * 2;
    } else if (code == 22 && !fixed) {
      direction = 10 - direction;
    } else if (code == 29) {
      speed = std::clamp(value, 1, 6);
    } else if (code == 30) {
      frequency = std::clamp(value, 1, 5);
    } else if (code == 31 || code == 32) {
      walking = code == 31;
    } else if (code == 33 || code == 34) {
      stepping = code == 33;
    } else if (code == 35 || code == 36) {
      fixed = code == 35;
    } else if (code == 37 || code == 38) {
      through = code == 37;
    }

    if (type == 3 && (success || skip)) {
      ++m_index;
    }
  }

private:
  size_t m_index{};
  int m_wait{};
  int m_idle{};
  unsigned m_seed{};

  void advance() {
    const float step = float(1 << std::clamp(speed, 1, 6)) / 256;
    realX += std::clamp(x - realX, -step, step);
    realY += std::clamp(y - realY, -step, step);
  }
};
} // namespace rpgm
