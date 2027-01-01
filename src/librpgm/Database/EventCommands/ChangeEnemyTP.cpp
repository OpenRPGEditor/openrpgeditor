#include "Database/EventCommands/ChangeEnemyTP.hpp"
#include "Database/TroopNameScope.hpp"

#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Utils/Translation.hpp"
#include <format>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

ChangeEnemyTPCommand::ChangeEnemyTPCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(troopMember);
  parameters.at(1).get_to(troopMemberOp);
  parameters.at(2).get_to(quantitySource);
  parameters.at(3).get_to(quantity);
}

void ChangeEnemyTPCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(troopMember);
  out.push_back(troopMemberOp);
  out.push_back(quantitySource);
  out.push_back(quantity);
}

std::string ChangeEnemyTPCommand::stringRep(const Database& db, const bool colored) const {
  const auto enemyStr = rpgm::TroopNameScope::label(db, m_troopId, troopMember);

  std::string quantityStr;
  if (quantitySource == QuantityChangeSource::Variable) {
    quantityStr = std::format("{{{}}}", db.variableNameOrId(quantity));
  } else {
    quantityStr = std::format("{}", quantity);
  }

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Change Enemy TP") + COLON.data() + enemyStr + ", " + DecodeEnumName(troopMemberOp) + " " +
         quantityStr + ColorFormatter::popColor(colored);
}