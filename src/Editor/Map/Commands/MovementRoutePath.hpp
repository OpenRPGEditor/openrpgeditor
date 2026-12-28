#pragma once

#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include <magic_enum/magic_enum.hpp>

#include "Editor/Project/Project.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <limits>
#include <optional>
#include <utility>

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
    int direction{magic_enum::enum_integer(Direction::Down)};
    int speed{magic_enum::enum_integer(MovementSpeed::Normal)};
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
      character.speed = std::clamp(route.speed, magic_enum::enum_integer(MovementSpeed::x8_Slower), magic_enum::enum_integer(MovementSpeed::x4_Faster));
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
    if (page.contains("moveSpeed") && page.at("moveSpeed").is_number_integer()) {
      character.speed = std::clamp(page.at("moveSpeed").get<int>(), magic_enum::enum_integer(MovementSpeed::x8_Slower), magic_enum::enum_integer(MovementSpeed::x4_Faster));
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
      return actor.id != m_eventId && actor.priority == magic_enum::enum_integer(EventPriority::Same_as_characters) && actor.occupies(p.x, p.y);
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
      if (!command.contains("code") || !command.at("code").is_number_integer()) {
        steps.push_back({state, state, Kind::Unknown, state.at});
        continue;
      }

      const auto code = static_cast<EventCode>(command.at("code").get<int>());
      if (code == EventCode::Event_Dummy) {
        break;
      }

      const auto args = command.find("parameters");
      const auto arg = [&](size_t index) {
        return args != command.end() && args->is_array() && index < args->size() && (*args)[index].is_number_integer() ? std::clamp((*args)[index].get<int>(), -36000, 36000) : 0;
      };

      auto& step = steps.emplace_back();
      step.before = state;
      step.target = state.at;
      if (code == EventCode::Jump) {
        const int dx = arg(0);
        const int dy = arg(1);
        step.target = {state.at.x + dx, state.at.y + dy};
        if (!state.fixed && (dx || dy)) {
          state.direction = facing(dx, dy);
        }

        if (inside(step.target)) {
          state.at = step.target;
          step.kind = Kind::Jump;
          step.duration = 2 * (10 + int(std::round(std::hypot(dx, dy))) - state.speed);
        } else {
          step.kind = Kind::Blocked;
        }
      } else if (code == EventCode::Wait_del_Movement) {
        step.kind = Kind::Wait;
        step.duration = std::max(1, arg(0));
      } else if (code == EventCode::Move_at_Random || code == EventCode::Turn_90_deg_Left_or_Right || code == EventCode::Turn_at_Random || code == EventCode::Script_del_Movement ||
                 ((code == EventCode::Move_toward_Player || code == EventCode::Move_away_from_Player || code == EventCode::Turn_toward_Player || code == EventCode::Turn_away_from_Player) &&
                  !m_player)) {
        step.kind = Kind::Unknown;
        step.duration = 12;
      } else if (code == EventCode::Turn_90_deg_Right || code == EventCode::Turn_90_deg_Left || code == EventCode::Turn_toward_Player || code == EventCode::Turn_away_from_Player) {
        step.kind = Kind::Turn;
        if (!state.fixed) {
          if (code == EventCode::Turn_90_deg_Right || code == EventCode::Turn_90_deg_Left) {
            constexpr std::array right{Direction::Retain, Direction::Left, Direction::Up, Direction::Down, Direction::Right};
            const int direction = magic_enum::enum_integer(right.at(state.direction / magic_enum::enum_integer(Direction::Down)));
            state.direction = code == EventCode::Turn_90_deg_Right ? direction : opposite(direction);
          } else {
            const auto dx = m_player->x - state.at.x;
            const auto dy = m_player->y - state.at.y;
            if (dx || dy) {
              const int direction = facing(dx, dy);
              state.direction = code == EventCode::Turn_toward_Player ? direction : opposite(direction);
            }
          }
        }
      } else if (code == EventCode::Transparent_ON || code == EventCode::Transparent_OFF) {
        state.hidden = code == EventCode::Transparent_ON;
      } else if (code == EventCode::Change_Image && args != command.end() && args->is_array() && !args->empty() && args->front().is_string()) {
        state.graphic = EventGraphic::loadImage({{"characterName", args->front()}, {"characterIndex", arg(1)}});
      } else {
        // Run one independent command through the same movement rules as
        // the map canvas. The route editor needs the result even on failure.
        EventMotion motion;
        motion.type = magic_enum::enum_integer(MoveType::Custom);
        motion.frequency = magic_enum::enum_integer(MovementFrequency::Highest);
        motion.speed = state.speed;
        motion.fixed = state.fixed;
        motion.direction = state.direction;
        motion.walking = state.walking;
        motion.stepping = state.stepping;
        motion.route.push_back({.code = magic_enum::enum_integer(code), .value = arg(0)});
        motion.start({.id = m_eventId, .x = state.at.x, .y = state.at.y, .priority = magic_enum::enum_integer(EventPriority::Same_as_characters), .through = state.through});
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
        if (code >= EventCode::Move_Down && code <= EventCode::_1_Step_Backward) {
          step.kind = state.at == step.before.at ? Kind::Blocked : Kind::Move;
          step.duration = 256 >> state.speed;
        } else if (code >= EventCode::Turn_Down && code <= EventCode::Turn_180_deg) {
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

  [[nodiscard]] static constexpr Point displacement(EventCode move) {
    switch (move) {
    case EventCode::Move_Down:
      return {.x = 0, .y = 1};
    case EventCode::Move_Left:
      return {.x = -1, .y = 0};
    case EventCode::Move_Right:
      return {.x = 1, .y = 0};
    case EventCode::Move_Up:
      return {.x = 0, .y = -1};
    default:
      return {};
    }
  }

  [[nodiscard]] std::vector<int> pathFrom(const State& state, Point target) const {
    if (!ready() || !inside(target) || !inside(state.at) || state.at == target) {
      return {};
    }

    const auto index = [&](Point p) {
      return p.y * width() + p.x;
    };

    constexpr std::array moves{EventCode::Move_Down, EventCode::Move_Left, EventCode::Move_Right, EventCode::Move_Up};

    // Most drag samples are immediate neighbors. Avoid a map-sized search for them.
    for (const auto move : moves) {
      const auto delta = displacement(move);
      if (state.at.x + delta.x == target.x && state.at.y + delta.y == target.y && canMove(state.at, delta.x, delta.y, state.through)) {
        return {magic_enum::enum_integer(move)};
      }
    }

    std::vector<unsigned char> from(static_cast<std::size_t>(width()) * height());
    constexpr unsigned char origin = std::numeric_limits<unsigned char>::max();
    from.at(index(state.at)) = origin;
    std::deque<Point> queue{state.at};
    while (!queue.empty() && from.at(index(target)) == 0) {
      const auto point = queue.front();
      queue.pop_front();
      for (const auto move : moves) {
        const auto delta = displacement(move);
        const Point next{.x = point.x + delta.x, .y = point.y + delta.y};
        if (inside(next) && from.at(index(next)) == 0 && canMove(point, delta.x, delta.y, state.through)) {
          from.at(index(next)) = static_cast<unsigned char>(move);
          queue.push_back(next);
        }
      }
    }

    if (from.at(index(target)) == 0) {
      return {};
    }

    std::vector<int> result;
    while (target != state.at) {
      const auto move = static_cast<EventCode>(from.at(index(target)));
      result.push_back(magic_enum::enum_integer(move));
      const auto delta = displacement(move);
      target.x -= delta.x;
      target.y -= delta.y;
    }

    std::ranges::reverse(result);
    return result;
  }

  State character;
  State start;
  bool known{};
  std::vector<Step> steps;

private:
  static int facing(int dx, int dy) {
    if (std::abs(dx) > std::abs(dy)) {
      return magic_enum::enum_integer(dx > 0 ? Direction::Right : Direction::Left);
    }

    return magic_enum::enum_integer(dy > 0 ? Direction::Down : Direction::Up);
  }

  static int opposite(int direction) {
    return magic_enum::enum_integer(Direction::Up) + magic_enum::enum_integer(Direction::Down) - direction;
  }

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
