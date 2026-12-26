#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/Database.hpp"

SetVehicleLocationCommand::SetVehicleLocationCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(vehicle);
  parameters.at(1).get_to(mode);
  parameters.at(2).get_to(mapId);
  parameters.at(3).get_to(x);
  parameters.at(4).get_to(y);
}

void SetVehicleLocationCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(vehicle);
  out.push_back(mode);
  out.push_back(mapId);
  out.push_back(x);
  out.push_back(y);
}

std::string SetVehicleLocationCommand::stringRep(const Database& db, const bool colored) const {
  const auto prefix = indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Set Vehicle Location") + colon.data() + DecodeEnumName(vehicle) + ",";
  const auto suffix = ColorFormatter::popColor(colored);

  if (mode == TransferMode::Variable_Designation) {
    return prefix + std::format(" {{{}}} ({{{}}},{{{}}}) ", db.variableNameOrId(mapId), db.variableNameOrId(x), db.variableNameOrId(y)) + suffix;
  }
  return prefix + std::format(" {} ({}, {})", db.mapNameOrId(mapId), x, y) + suffix;
}
