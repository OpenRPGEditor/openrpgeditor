#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/Database.hpp"
#include "Database/Globals.hpp"

GetLocationInfoCommand::GetLocationInfoCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(variable);
  parameters.at(1).get_to(type);
  parameters.at(2).get_to(source);
  parameters.at(3).get_to(x);

  if (source != LocationSource::Character) {
    parameters.at(4).get_to(y);
  }
}

void GetLocationInfoCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(variable);
  out.push_back(type);
  out.push_back(source);
  out.push_back(x);

  if (source != LocationSource::Character) {
    out.push_back(y);
  }
}

std::string GetLocationInfoCommand::stringRep(const Database& db, const bool colored) const {
  const auto label =
      indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Get Location Info") + COLON.data() + db.variableNameOrId(variable) + ", " + DecodeEnumName(type);
  if (source == LocationSource::Character) {
    return label + ", " + db.eventNameOrId(x) + ColorFormatter::popColor(colored);
  }
  if (source == LocationSource::Designation_with_variables) {
    return label + std::format(", ({{{}}},{{{}}})", db.variableNameOrId(x), db.variableNameOrId(y)) + ColorFormatter::popColor(colored);
  }
  return label + std::format(", ({},{})", x, y) + ColorFormatter::popColor(colored);
}
