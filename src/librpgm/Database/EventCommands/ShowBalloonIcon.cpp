#include "Database/EventCommands/ShowBalloonIcon.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Utils/Translation.hpp"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

ShowBalloonIconCommand::ShowBalloonIconCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(id);
  parameters.at(1).get_to(index);
  parameters.at(2).get_to(waitForCompletion);
}

void ShowBalloonIconCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(id);
  out.push_back(index);
  out.push_back(waitForCompletion);
}

std::string ShowBalloonIconCommand::stringRep(const Database& db, const bool colored) const {
  const auto evName = db.eventNameOrId(id);
  std::string suffix;
  if (waitForCompletion) {
    suffix = ColorFormatter::getColor(FormatColor::Gray, colored) + " " + Database::parentheses(trNOOP("Wait")) + ColorFormatter::popColor(colored);
  }

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Show Balloon Icon") + COLON.data() + evName + ", " + DecodeEnumName(index) +
         ColorFormatter::popColor(colored) + suffix;
}
