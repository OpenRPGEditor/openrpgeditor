#include "Database/EventCommands/EnemyTransform.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/TroopNameScope.hpp"
#include "Utils/Translation.hpp"
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

EnemyTransformCommand::EnemyTransformCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(troopMember);
  parameters.at(1).get_to(enemy);
}

void EnemyTransformCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(troopMember);
  out.push_back(enemy);
}

std::string EnemyTransformCommand::stringRep(const Database& db, const bool colored) const {
  const auto name = rpgm::TroopNameScope::label(db, m_troopId, troopMember);

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Enemy Transform") + COLON.data() + name + ", " + db.enemyNameOrId(enemy) +
         ColorFormatter::popColor(colored);
}
