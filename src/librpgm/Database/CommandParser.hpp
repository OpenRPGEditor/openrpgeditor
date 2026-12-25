#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/TrackedVector.hpp"

struct CommandParser {
  nlohmann::ordered_json parser;
  int index = 0;

  TrackedVector<std::shared_ptr<IEventCommand>> parse(const nlohmann::ordered_json& data);
  static void serialize(nlohmann::ordered_json& data, const TrackedVector<std::shared_ptr<IEventCommand>>& list, bool movementRoute = false, bool oldValues = false);

  EventCode nextEventCommand() {
    if (index + 1 >= parser.size()) {
      return EventCode::Event_Dummy;
    }

    EventCode ret;
    parser[index + 1].at("code").get_to(ret);
    return ret;
  }

  nlohmann::ordered_json& currentCommand() {
    return parser[index];
  }
};