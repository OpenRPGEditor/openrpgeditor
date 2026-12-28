#include "Database/EventCommands/ShowBattleAnimation.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Utils/Translation.hpp"
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

ShowBattleAnimationCommand::ShowBattleAnimationCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(enemy);
  parameters.at(1).get_to(animation);
  parameters.at(2).get_to(targetAllEnemies);
}

void ShowBattleAnimationCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(enemy);
  out.push_back(animation);
  out.push_back(targetAllEnemies);
}

std::string ShowBattleAnimationCommand::stringRep(const Database& db, const bool colored) const {
  std::string target;
  if (targetAllEnemies || enemy < 0) {
    target = rpgm::i18n::tr("Entire Troop");
  } else {
    target = std::format("#{}", static_cast<long long>(enemy) + 1);
    if (m_troopId > 0) {
      target += " " + db.troopMemberName(m_troopId, enemy);
    }
  }

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Show Battle Animation") + COLON.data() + target + ", " + db.animationNameOrId(animation) +
         ColorFormatter::popColor(colored);
}
