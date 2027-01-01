#include "Database/EventCommands/ChangeEnemyState.hpp"
#include "Database/TroopNameScope.hpp"

#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Utils/Translation.hpp"
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

ChangeEnemyStateCommand::ChangeEnemyStateCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(troopMember);
  parameters.at(1).get_to(troopMemberOp);
  parameters.at(2).get_to(state);
}

void ChangeEnemyStateCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(troopMember);
  out.push_back(troopMemberOp);
  out.push_back(state);
}

std::string ChangeEnemyStateCommand::stringRep(const Database& db, const bool colored) const {
  const auto enemyStr = rpgm::TroopNameScope::label(db, m_troopId, troopMember);

  const auto stStr = db.stateNameOrId(state);
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Change Enemy State") + COLON.data() + enemyStr + ", " + DecodeEnumName(troopMemberOp) + " " +
         stStr + ColorFormatter::popColor(colored);
}
