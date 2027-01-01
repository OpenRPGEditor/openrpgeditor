#include "Database/EventCommands/EnemyRecoverAll.hpp"
#include "Database/TroopNameScope.hpp"

#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Utils/Translation.hpp"
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

EnemyRecoverAllCommand::EnemyRecoverAllCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(troopMember);
}

void EnemyRecoverAllCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(troopMember);
}

std::string EnemyRecoverAllCommand::stringRep(const Database& db, const bool colored) const {
  const auto name = rpgm::TroopNameScope::label(db, m_troopId, troopMember);

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Enemy Recover All") + COLON.data() + name + ColorFormatter::popColor(colored);
}
