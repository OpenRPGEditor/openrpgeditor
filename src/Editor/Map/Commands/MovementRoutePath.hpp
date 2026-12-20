#pragma once

#include "Editor/Project/Project.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <optional>

namespace editor {
class MovementRoutePath {
public:
  struct Point {
    int x{};
    int y{};
    bool operator==(const Point&) const = default;
  };

  struct State {
    Point at;
    int direction{2};
    int speed{4};
    bool through{};
    bool fixed{};
    bool walking{true};
    bool stepping{};
    bool hidden{};
    EventGraphic graphic;
  };

  enum class Kind {
    Other,
    Move,
    Turn,
    Jump,
    Wait,
    Blocked,
    Unknown
  };

  struct Step {
    State before;
    State after;
    Kind kind{Kind::Other};
    Point target;
    int duration{1};
  };

  void setMap(const MapState* map, int eventId) {
    m_map = map;
    m_eventId = eventId;
    m_player.reset();
    if (map && !map->actors.empty() && map->actors.front().id == 0) {
      m_player = Point{map->actors.front().x, map->actors.front().y};
    }

    clearCharacter();
  }

  void clearCharacter() {
    character = {};
    character.at = {width() / 2, height() / 2};
    const int row = m_map ? m_map->eventRow(m_eventId) : -1;
    known = row >= 0;
    if (!known) {
      return;
    }

    const auto& actor = m_map->actors[row];
    character.at = {actor.x, actor.y};
    character.through = actor.through;
    if (size_t(row) < m_map->graphics.size()) {
      character.graphic = m_map->graphics[row];
      character.direction = character.graphic.initialDirection;
    }

    if (size_t(row) < m_map->routes.size()) {
      const auto& route = m_map->routes[row];
      character.speed = std::clamp(route.speed, 1, 6);
      character.fixed = route.fixed;
      character.walking = route.walking;
      character.stepping = route.stepping;
    }
  }

  void setCharacter(int x, int y, const Json& page) {
    character.at = {x, y};
    character.graphic = EventGraphic::load(page);
    character.direction = character.graphic.initialDirection;
    character.fixed = page.contains("directionFix") && page["directionFix"] == true;
    character.through = page.contains("through") && page["through"] == true;
    character.walking = !page.contains("walkAnime") || page["walkAnime"] == true;
    character.stepping = character.graphic.stepping;
    if (page.contains("moveSpeed") && page["moveSpeed"].is_number_integer()) {
      character.speed = std::clamp(page["moveSpeed"].get<int>(), 1, 6);
    }

    known = true;
  }

  [[nodiscard]] int width() const {
    return m_map ? m_map->document.width : 0;
  }

  [[nodiscard]] int height() const {
    return m_map ? m_map->document.height : 0;
  }

  [[nodiscard]] bool inside(Point p) const {
    return p.x >= 0 && p.y >= 0 && p.x < width() && p.y < height();
  }

  [[nodiscard]] bool ready() const {
    if (width() <= 0 || height() <= 0 || size_t(width()) * height() > 4000000 || m_map->motion.size() > m_map->actors.size() || m_map->motion.size() > m_map->graphics.size()) {
      return false;
    }

    for (int layer = 0; layer < 4; ++layer) {
      if (m_map->layers[layer].cells().size() < size_t(width()) * height()) {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] const MapState* map() const {
    return m_map;
  }

  [[nodiscard]] int eventId() const {
    return m_eventId;
  }

  [[nodiscard]] State stateAt(int row) const {
    if (row >= 0 && size_t(row) < steps.size()) {
      return steps[row].before;
    }

    return steps.empty() ? start : steps.back().after;
  }

  [[nodiscard]] bool blocked(Point p) const {
    return std::ranges::any_of(m_map->actors, [&](const auto& actor) {
      return actor.id != m_eventId && actor.priority == 1 && actor.occupies(p.x, p.y);
    });
  }

  void build(const Json& route, const std::optional<Point>& origin) {
    steps.clear();
    start = character;
    if (origin) {
      start.at = *origin;
    }

    if (!ready() || !inside(start.at) || !route.contains("list") || !route["list"].is_array()) {
      return;
    }

    auto state = start;
    for (const auto& command : route["list"]) {
      if (!command.contains("code") || !command["code"].is_number_integer()) {
        steps.push_back({state, state, Kind::Unknown, state.at});
        continue;
      }

      const auto code = command["code"].get<int>();
      if (code == 0) {
        break;
      }

      const auto args = command.find("parameters");
      const auto arg = [&](size_t index) {
        return args != command.end() && args->is_array() && index < args->size() && (*args)[index].is_number_integer() ? std::clamp((*args)[index].get<int>(), -36000, 36000) : 0;
      };

      auto& step = steps.emplace_back();
      step.before = state;
      step.target = state.at;
      if (code == 14) {
        const int dx = arg(0);
        const int dy = arg(1);
        step.target = {state.at.x + dx, state.at.y + dy};
        if (!state.fixed && (dx || dy)) {
          state.direction = std::abs(dx) > std::abs(dy) ? (dx > 0 ? 6 : 4) : (dy > 0 ? 2 : 8);
        }

        if (inside(step.target)) {
          state.at = step.target;
          step.kind = Kind::Jump;
          step.duration = 2 * (10 + int(std::round(std::hypot(dx, dy))) - state.speed);
        } else {
          step.kind = Kind::Blocked;
        }
      } else if (code == 15) {
        step.kind = Kind::Wait;
        step.duration = std::max(1, arg(0));
      } else if (code == 9 || code == 23 || code == 24 || code == 45 || ((code == 10 || code == 11 || code == 25 || code == 26) && !m_player)) {
        step.kind = Kind::Unknown;
        step.duration = 12;
      } else if (code == 20 || code == 21 || code == 25 || code == 26) {
        step.kind = Kind::Turn;
        if (!state.fixed) {
          if (code == 20 || code == 21) {
            constexpr int right[]{0, 4, 8, 2, 6};
            const int d = right[state.direction / 2];
            state.direction = code == 20 ? d : 10 - d;
          } else {
            const auto dx = m_player->x - state.at.x;
            const auto dy = m_player->y - state.at.y;
            if (dx || dy) {
              const int d = std::abs(dx) > std::abs(dy) ? (dx > 0 ? 6 : 4) : (dy > 0 ? 2 : 8);
              state.direction = code == 25 ? d : 10 - d;
            }
          }
        }
      } else if (code == 39 || code == 40) {
        state.hidden = code == 39;
      } else if (code == 41 && args != command.end() && args->is_array() && !args->empty() && args->front().is_string()) {
        state.graphic = EventGraphic::loadImage({{"characterName", args->front()}, {"characterIndex", arg(1)}});
      } else {
        // Run one independent command through the same movement rules as
        // the map canvas. The route editor needs the result even on failure.
        rpgm::EventMotion motion;
        motion.type = 3;
        motion.frequency = 5;
        motion.speed = state.speed;
        motion.fixed = state.fixed;
        motion.direction = state.direction;
        motion.walking = state.walking;
        motion.stepping = state.stepping;
        motion.route.push_back({code, arg(0)});
        motion.start({m_eventId, state.at.x, state.at.y, 1, state.through});
        motion.tick(
            [&](int dx, int dy) {
              step.target = {state.at.x + dx, state.at.y + dy};
              return canMove(state.at, dx, dy, state.through);
            },
            m_player ? m_player->x : -1, m_player ? m_player->y : -1);
        state.at = {motion.x, motion.y};
        state.direction = motion.direction;
        state.speed = motion.speed;
        state.through = motion.through;
        state.fixed = motion.fixed;
        state.walking = motion.walking;
        state.stepping = motion.stepping;
        if (code >= 1 && code <= 13) {
          step.kind = state.at == step.before.at ? Kind::Blocked : Kind::Move;
          step.duration = 256 >> state.speed;
        } else if (code >= 16 && code <= 22) {
          step.kind = Kind::Turn;
        }
      }

      if (step.kind == Kind::Blocked || step.kind == Kind::Turn) {
        step.duration = 10;
      }

      step.after = state;
    }
  }

  [[nodiscard]] std::vector<int> pathTo(int insertAt, Point target) const {
    return pathFrom(stateAt(insertAt), target);
  }

  [[nodiscard]] std::vector<int> pathFrom(const State& state, Point target) const {
    if (!ready() || !inside(target) || !inside(state.at) || state.at == target) {
      return {};
    }

    const auto index = [&](Point p) {
      return p.y * width() + p.x;
    };

    constexpr int dx[]{0, 0, -1, 1, 0};
    constexpr int dy[]{0, 1, 0, 0, -1};
    // Most drag samples are immediate neighbors. Avoid a map-sized search for them.
    for (int code = 1; code <= 4; ++code) {
      if (state.at.x + dx[code] == target.x && state.at.y + dy[code] == target.y && canMove(state.at, dx[code], dy[code], state.through)) {
        return {code};
      }
    }

    std::vector<unsigned char> from(size_t(width()) * height());
    from[index(state.at)] = 5;
    std::deque<Point> queue{state.at};
    while (!queue.empty() && !from[index(target)]) {
      const auto p = queue.front();
      queue.pop_front();
      for (int code = 1; code <= 4; ++code) {
        const Point next{p.x + dx[code], p.y + dy[code]};
        if (inside(next) && !from[index(next)] && canMove(p, dx[code], dy[code], state.through)) {
          from[index(next)] = code;
          queue.push_back(next);
        }
      }
    }

    if (!from[index(target)]) {
      return {};
    }

    std::vector<int> result;
    while (target != state.at) {
      const int code = from[index(target)];
      result.push_back(code);
      target.x -= dx[code];
      target.y -= dy[code];
    }

    std::ranges::reverse(result);
    return result;
  }

  State character;
  State start;
  bool known{};
  std::vector<Step> steps;

private:
  bool canMove(Point from, int dx, int dy, bool through) const {
    const Point to{from.x + dx, from.y + dy};
    if (!inside(to)) {
      return false;
    }

    if (through) {
      return true;
    }

    if (dx && dy) {
      return (canMove(from, dx, 0, false) && canMove({to.x, from.y}, 0, dy, false)) || (canMove(from, 0, dy, false) && canMove({from.x, to.y}, dx, 0, false));
    }

    const int bit = dx > 0 ? 4 : dx < 0 ? 2 : dy > 0 ? 1 : 8;
    return m_map->passage(from.x, from.y, bit) && m_map->passage(to.x, to.y, 8 / bit) && !blocked(to);
  }

  const MapState* m_map{};
  int m_eventId{};
  std::optional<Point> m_player;
};
} // namespace editor
