#include "Editor/Map/EventMotion.hpp"

#include "Database/EventCode.hpp"
#include "Database/EventState.hpp"
#include "Database/Globals.hpp"
#include <array>
#include <utility>

namespace {
constexpr editor::RouteCommand step(EventCode code) {
  return {.code = std::to_underlying(code)};
}

bool checkTurns(MovementFrequency frequency, int interval, bool locked) {
  editor::EventMotion motion;
  motion.type = std::to_underlying(MoveType::Custom);
  motion.frequency = std::to_underlying(frequency);
  motion.direction = std::to_underlying(Direction::Right);
  motion.repeat = true;
  motion.route = {step(EventCode::Turn_Up), step(EventCode::Turn_Right), step(EventCode::Turn_Down), step(EventCode::Turn_Right), step(EventCode::Event_Dummy)};
  motion.start(rpgm::EventState{.id = 45, .x = 62, .y = 62});

  constexpr std::array turns{Direction::Up, Direction::Right, Direction::Down, Direction::Right};
  auto expected = Direction::Right;
  for (int cycle = 0; cycle < 2; ++cycle) {
    for (const auto facing : turns) {
      motion.fixed = locked && cycle == 0 && facing == Direction::Right;
      for (int tick = 1; tick <= interval; ++tick) {
        motion.tick(
            [](int, int) {
              return false;
            },
            -1, -1);
        if (tick == interval && !motion.fixed) {
          expected = facing;
        }

        if (motion.direction != std::to_underlying(expected) || motion.moving()) {
          return false;
        }
      }
    }
  }

  return true;
}
} // namespace

int main() {
  return checkTurns(MovementFrequency::Normal, 61, false) && checkTurns(MovementFrequency::Normal, 61, true) && checkTurns(MovementFrequency::Highest, 1, false) &&
                 checkTurns(MovementFrequency::Lowest, 121, false)
             ? 0
             : 1;
}
