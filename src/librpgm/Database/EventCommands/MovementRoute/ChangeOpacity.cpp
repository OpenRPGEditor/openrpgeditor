#include "Database/EventCommands/MovementRoute/ChangeOpacity.hpp"

MovementChangeOpacityCommand::MovementChangeOpacityCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IMovementRouteStep(indent) {
  parameters.at(0).get_to(opacity);
}

void MovementChangeOpacityCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(opacity);
}

std::string MovementChangeOpacityCommand::stringRep(const Database& db, const bool colored) const {
  return symbol(code()) + rpgm::i18n::tr("Opacity") + colon.data() + std::to_string(opacity);
}
