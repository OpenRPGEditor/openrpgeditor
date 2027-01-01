#include "Database/EventCommands/ChangeEnemyHP.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/TroopNameScope.hpp"
#include "Utils/Translation.hpp"
#include <format>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

ChangeEnemyHPCommand::ChangeEnemyHPCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(troopMember);
  parameters.at(1).get_to(troopMemberOp);
  parameters.at(2).get_to(quantitySource);
  parameters.at(3).get_to(quantity);
  parameters.at(4).get_to(allowKnockOut);
}

void ChangeEnemyHPCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(troopMember);
  out.push_back(troopMemberOp);
  out.push_back(quantitySource);
  out.push_back(quantity);
  out.push_back(allowKnockOut);
}

std::string ChangeEnemyHPCommand::stringRep(const Database& db, const bool colored) const {
  const auto enemyStr = rpgm::TroopNameScope::label(db, m_troopId, troopMember);

  std::string quantityStr;
  if (quantitySource == QuantityChangeSource::Variable) {
    quantityStr = std::format("{{{}}}", db.variableNameOrId(quantity));
  } else {
    quantityStr = std::format("{}", quantity);
  }

  std::string suffix;
  if (allowKnockOut) {
    suffix = ColorFormatter::getColor(FormatColor::Gray, colored) + " " + Database::parentheses(trNOOP("Allow Knockout")) + ColorFormatter::popColor(colored);
  }

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Change Enemy HP") + COLON.data() + enemyStr + ", " + DecodeEnumName(troopMemberOp) + " " +
         quantityStr + ColorFormatter::popColor(colored) + suffix;
}
