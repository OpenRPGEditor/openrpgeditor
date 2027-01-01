#include "Database/EventCommands/SetEventLocation.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Utils/Translation.hpp"

#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

SetEventLocationCommand::SetEventLocationCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent)
, m_omitY(parameters.size() == 3)
, m_nullY(parameters.size() > 3 && parameters.at(3).is_null())
, m_omitDirection(parameters.size() < 5) {
  parameters.at(0).get_to(event);
  parameters.at(1).get_to(mode);
  parameters.at(2).get_to(x); // Stores event designation ID
  if (!m_omitY && !m_nullY) {
    parameters.at(3).get_to(y);
  }

  if (!m_omitDirection) {
    parameters.at(4).get_to(direction);
  }
}

void SetEventLocationCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(event);
  out.push_back(mode);
  out.push_back(x); // Stores event designation ID
  const bool exchange = mode == TransferMode::Exchange_With_Another_Event;
  const bool facing = !m_omitDirection || direction != Direction::Retain;
  if (exchange && m_nullY) {
    out.push_back(nullptr);
  } else if (!exchange || !m_omitY || facing) {
    out.push_back(y);
  }

  if (facing) {
    out.push_back(direction);
  }
}

std::string SetEventLocationCommand::stringRep(const Database& db, const bool colored) const {
  const auto evName = db.eventNameOrId(event);
  const auto prefix = indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Set Event Location") + COLON.data() + evName;
  const auto suffix = direction == Direction::Retain
                          ? ""
                          : ColorFormatter::getColor(FormatColor::Gray, colored) + " (" + rpgm::i18n::tr("Direction") + ": " + DecodeEnumName(direction) + ")" + ColorFormatter::popColor(colored);

  if (mode == TransferMode::Variable_Designation) {
    return prefix + std::format(", ({{{}}},{{{}}})", db.variableNameOrId(x), db.variableNameOrId(y)) + ColorFormatter::popColor(colored) + suffix;
  }

  if (mode == TransferMode::Exchange_With_Another_Event) {
    return prefix + ", " + trNOOP("Exchange with") + " " + db.eventNameOrId(x) + ColorFormatter::popColor(colored) + suffix;
  }

  return prefix + std::format(", ({}, {})", x, y) + ColorFormatter::popColor(colored) + suffix;
}
