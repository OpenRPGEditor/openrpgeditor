#ifndef RPGM_COMMAND_PARSER_HPP
#define RPGM_COMMAND_PARSER_HPP

#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/TrackedVector.hpp"
#include <cstddef>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <utility>

struct CommandParser {
  nlohmann::ordered_json parser;
  int index = 0;

  TrackedVector<std::shared_ptr<IEventCommand>> parse(const nlohmann::ordered_json& data);
  static void serialize(nlohmann::ordered_json& data, const TrackedVector<std::shared_ptr<IEventCommand>>& list, bool movementRoute = false, bool oldValues = false);

  // Step numbers count serialized rows, including gaps left by invalid records.
  using RowVisitor = std::function<void(const std::shared_ptr<IEventCommand>&, int)>;
  static void visitRows(const TrackedVector<std::shared_ptr<IEventCommand>>& list, const RowVisitor& visit);

  [[nodiscard]] EventCode nextEventCommand() const {
    if (index < 0 || std::cmp_greater_equal(static_cast<std::size_t>(index) + 1, parser.size())) {
      return EventCode::Event_Dummy;
    }

    const auto& next = parser.at(static_cast<std::size_t>(index) + 1);
    const auto code = next.find("code");
    if (code == next.end() || !code->is_number_integer()) {
      return EventCode::Event_Dummy;
    }

    return code->get<EventCode>();
  }

  nlohmann::ordered_json& currentCommand() {
    return parser.at(index);
  }
};
#endif
