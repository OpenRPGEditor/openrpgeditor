#include "Editor/Map/EventMotion.hpp"

#include "Database/EventCode.hpp"
#include "Database/EventState.hpp"
#include "Database/Globals.hpp"
#include <array>
#include <initializer_list>
#include <magic_enum/magic_enum.hpp>

namespace {
constexpr editor::RouteCommand step(EventCode code) {
  return {.code = magic_enum::enum_integer(code)};
}

bool checkTurns(MovementFrequency frequency, int interval, bool locked) {
  editor::EventMotion motion;
  motion.type = magic_enum::enum_integer(MoveType::Custom);
  motion.frequency = magic_enum::enum_integer(frequency);
  motion.direction = magic_enum::enum_integer(Direction::Right);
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

        if (motion.direction != magic_enum::enum_integer(expected) || motion.moving()) {
          return false;
        }
      }
    }
  }

  return true;
}

bool checkAttachments() {
  using Link = editor::EventAttachment;
  const auto horizontal = Link::parse("$gameMap._events[177]._x = $gameMap._events[265]._x");
  const auto vertical = Link::parse(" $gameMap._events[ 2 ]._y=$gameMap._events[350]._y; ");
  if (horizontal.target != 177 || horizontal.source != 265 || horizontal.axis != Link::Axis::Horizontal || vertical.target != 2 || vertical.source != 350 || vertical.axis != Link::Axis::Vertical) {
    return false;
  }

  for (const auto* invalid : {
           "$gameMap._events[1]._x=$gameMap._events[2]._y",
           "$gameMap._events[1]._x=$gameMap._events[2]._x;run()",
           "$gameMap._events[1]._x=$gameMap._events[2]._x+1",
           "$gameMap._events[0]._x=$gameMap._events[2]._x",
       }) {
    if (Link::parse(invalid).target != 0) {
      return false;
    }
  }

  editor::EventMotion follower;
  editor::EventMotion leader;
  follower.start({.id = 177, .x = 76, .y = 58});
  leader.start({.id = 265, .x = 76, .y = 59});
  ++leader.x;
  leader.realX += 0.25F;
  follower.follow(leader, horizontal.axis);
  if (follower.x != 77 || follower.realX != leader.realX || follower.y != 58 || follower.realY != 58) {
    return false;
  }

  ++leader.y;
  leader.realY += 0.5F;
  follower.follow(leader, vertical.axis);
  return follower.y == leader.y && follower.realY == leader.realY;
}
} // namespace

int main() {
  return checkAttachments() && checkTurns(MovementFrequency::Normal, 61, false) && checkTurns(MovementFrequency::Normal, 61, true) && checkTurns(MovementFrequency::Highest, 1, false) &&
                 checkTurns(MovementFrequency::Lowest, 121, false)
             ? 0
             : 1;
}
