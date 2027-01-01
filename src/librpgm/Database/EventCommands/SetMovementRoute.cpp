#include "Database/EventCommands/SetMovementRoute.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/CommandParser.hpp"
#include "Database/Database.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/MovementParameters.hpp"
#include "Database/TrackedVector.hpp"
#include "Utils/Translation.hpp"

#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

MovementRouteStepCommand::MovementRouteStepCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  // Only the first operand is a movement step. Plugin operands are not commands.
  using Json = nlohmann::ordered_json;
  // An empty display row does not terminate the embedded movement route.
  if (parameters.is_array() && parameters.empty()) {
    return;
  }

  if (!parameters.is_array() || !parameters.front().contains("code")) {
    step = std::make_shared<EventDummy>();
    return;
  }

  CommandParser parser;
  const auto commands = parser.parse(parameters.size() == 1 ? parameters : Json::array({parameters.front()}));
  step = commands.front();
}

void MovementRouteStepCommand::serializeParameters(nlohmann::ordered_json& out) const {
  if (!step) {
    return;
  }

  const auto code = step->code();
  const bool doParameters = !rpgm::MovementParameters::forCode(code).fields.empty();
  step->serialize(out.emplace_back(), code != EventCode::Event_Dummy, doParameters);
}

SetMovementRouteCommand::SetMovementRouteCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(character);
  parameters.at(1).get_to(route);
}

void SetMovementRouteCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(character);
  out.push_back(route);
}

std::string SetMovementRouteCommand::stringRep(const Database& db, const bool colored) const {
  const auto name = DecodeEnumName(code());

  std::string stringSuffix;

  if (route.skippable() == true || route.wait() == true || route.repeat() == true) {
    stringSuffix += "(";
    if (route.repeat() == true) {
      stringSuffix += trNOOP("Repeat");
    }

    if (route.skippable() == true) {
      if (route.repeat() == true) {
        stringSuffix += ", ";
      }

      stringSuffix += trNOOP("Skip");
    }

    if (route.wait() == true) {
      if (route.repeat() == true || route.skippable() == true) {
        stringSuffix += ", ";
      }

      stringSuffix += trNOOP("Wait");
    }

    stringSuffix += ")";
  }

  std::string moveRoute = indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + name + COLON.data() + db.eventNameOrId(character) +
                          ColorFormatter::popColor(colored) + ColorFormatter::getColor(FormatColor::Gray, colored) + stringSuffix + ColorFormatter::popColor(colored);

  const std::string stepColor = ColorFormatter::getColorCode(EventCode::Movement_Route_Step, colored);
  const std::string stepSymbol = symbol(EventCode::Movement_Route_Step);
  const auto stepSpacing = std::string(name.length(), ' ');
  const std::string popColor = ColorFormatter::popColor(colored);
  for (const auto& row : editNodes) {
    if (!row) {
      continue;
    }

    moveRoute += '\n';
    moveRoute += indentText(row->indent());
    moveRoute += stepSymbol;
    moveRoute += stepColor;
    moveRoute += stepSpacing;
    moveRoute += COLON;
    moveRoute += row->step ? row->stringRep(db, colored) : trNOOP("Invalid command");
    moveRoute += popColor;
  }

  return moveRoute;
}
