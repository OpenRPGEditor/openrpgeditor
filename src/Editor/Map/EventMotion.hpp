#pragma once

#include "Database/EventCode.hpp"
#include "Database/EventState.hpp"
#include "Database/Globals.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <magic_enum/magic_enum.hpp>
#include <string_view>
#include <system_error>
#include <vector>

namespace editor {
struct RouteCommand {
  int code{};
  int value{};
};

struct EventAttachment {
  enum class Axis : std::uint8_t {
    Horizontal,
    Vertical,
  };
  int target{};
  int source{};
  Axis axis{};

  // Only a direct coordinate assignment is supported. Never evaluate project scripts.
  [[nodiscard]] static EventAttachment parse(std::string_view script) {
    const auto skipSpace = [&] {
      script.remove_prefix(std::min(script.size(), script.find_first_not_of(" \t\r\n")));
    };
    const auto consume = [&](std::string_view token) {
      skipSpace();
      if (!script.starts_with(token)) {
        return false;
      }

      script.remove_prefix(token.size());
      return true;
    };

    const auto reference = [&](int& id, Axis& coordinate) {
      if (!consume("$gameMap") || !consume(".") || !consume("_events") || !consume("[")) {
        return false;
      }

      skipSpace();
      if (script.empty() || script.front() == '0') {
        return false;
      }

      const auto number = std::from_chars(script.data(), script.data() + script.size(), id);
      if (number.ec != std::errc{} || id <= 0) {
        return false;
      }

      script.remove_prefix(static_cast<std::size_t>(number.ptr - script.data()));
      if (!consume("]") || !consume(".")) {
        return false;
      }

      if (consume("_x")) {
        coordinate = Axis::Horizontal;
        return true;
      }

      coordinate = Axis::Vertical;
      return consume("_y");
    };

    EventAttachment link;
    Axis sourceAxis{};
    if (!reference(link.target, link.axis) || !consume("=") || !reference(link.source, sourceAxis) || sourceAxis != link.axis || link.target == link.source) {
      return {};
    }

    consume(";");
    skipSpace();
    return script.empty() ? link : EventAttachment{};
  }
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
  EventAttachment attachment;

  void follow(const EventMotion& leader, EventAttachment::Axis axis) {
    if (axis == EventAttachment::Axis::Horizontal) {
      x = leader.x;
      realX = leader.realX;
    } else {
      y = leader.y;
      realY = leader.realY;
    }
  }

  int x{};
  int y{};
  float realX{};
  float realY{};

  void start(const rpgm::EventState& event) {
    x = event.x;
    y = event.y;
    realX = static_cast<float>(x);
    realY = static_cast<float>(y);
    through = event.through;
    m_index = 0;
    m_wait = m_idle = 0;
    m_seed = static_cast<unsigned>(event.id) + 1U;
  }

  [[nodiscard]] bool moving() const {
    return realX != static_cast<float>(x) || realY != static_cast<float>(y);
  }

  template <typename CanMove>
  void tick(CanMove canMove, int playerX, int playerY) {
    if (moving()) {
      advance();
      return;
    }
    if (type == 0) {
      return;
    }
    if (m_wait > 0) {
      --m_wait;
      return;
    }
    constexpr int ticksPerLevel = 30;
    const auto threshold = ticksPerLevel * (magic_enum::enum_integer(MovementFrequency::Highest) - frequency);
    if (m_idle <= ticksPerLevel * magic_enum::enum_integer(MovementFrequency::Highest)) {
      ++m_idle;
    }

    if (m_idle <= threshold) {
      return;
    }

    int code = type == 1 ? 9 : 10;
    int value = 0;
    if (type == 3) {
      if (route.empty()) {
        return;
      }
      if (m_index >= route.size() || route.at(m_index).code == 0) {
        if (!repeat) {
          return;
        }
        m_index = 0;
      }
      code = route.at(m_index).code;
      value = route.at(m_index).value;
    }

    bool success = true;
    if (code >= 1 && code <= 13) {
      int dx = 0;
      int dy = 0;
      if (code <= 8) {
        constexpr std::array xs{0, 0, -1, 1, 0, -1, 1, -1, 1};
        constexpr std::array ys{0, 1, 0, 0, -1, 1, 1, -1, -1};
        dx = xs.at(code);
        dy = ys.at(code);
      } else if ((code == 10 || code == 11) && playerX >= 0) {
        const int sign = code == 10 ? 1 : -1;
        if (std::abs(playerX - x) > std::abs(playerY - y)) {
          dx = (playerX > x ? 1 : -1) * sign;
        } else if (playerY != y) {
          dy = (playerY > y ? 1 : -1) * sign;
        }
      } else {
        m_seed = (m_seed * 1664525U) + 1013904223U;
        int facing = direction;
        if (code == 13) {
          facing = 10 - direction;
        } else if (code != 12) {
          facing = 2 + (static_cast<int>(m_seed >> 30U) * 2);
        }

        dx = (facing == 6) - (facing == 4);
        dy = (facing == 2) - (facing == 8);
      }
      if (!fixed && code != 13) {
        if (dx != 0) {
          direction = dx > 0 ? 6 : 4;
        } else {
          direction = dy > 0 ? 2 : 8;
        }
      }
      success = (dx != 0 || dy != 0) && canMove(dx, dy);
      m_idle = 0;
      if (success) {
        x += dx;
        y += dy;
        advance();
      }
    } else if (code == 15) {
      m_wait = std::clamp(value, 1, 36000) - 1;
    } else if (code >= magic_enum::enum_integer(EventCode::Turn_Down) && code <= magic_enum::enum_integer(EventCode::Turn_Up)) {
      constexpr std::array facings{Direction::Down, Direction::Left, Direction::Right, Direction::Up};
      turn(magic_enum::enum_integer(facings.at(static_cast<std::size_t>(code - magic_enum::enum_integer(EventCode::Turn_Down)))));
    } else if (code == magic_enum::enum_integer(EventCode::Turn_180_deg)) {
      turn(magic_enum::enum_integer(Direction::Down) + magic_enum::enum_integer(Direction::Up) - direction);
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
  std::size_t m_index{};
  int m_wait{};
  int m_idle{};
  unsigned m_seed{};

  void turn(int facing) {
    // MV and MZ restart the autonomous movement delay even when direction is locked.
    m_idle = 0;
    if (!fixed) {
      direction = facing;
    }
  }

  void advance() {
    const float step = static_cast<float>(1U << static_cast<unsigned>(std::clamp(speed, 1, 6))) / 256.0F;
    realX += std::clamp(static_cast<float>(x) - realX, -step, step);
    realY += std::clamp(static_cast<float>(y) - realY, -step, step);
  }
};
} // namespace editor
