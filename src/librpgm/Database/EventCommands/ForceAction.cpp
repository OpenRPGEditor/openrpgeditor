#include "Database/EventCommands/ForceAction.hpp"
#include "Database/TroopNameScope.hpp"

#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Utils/Translation.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

ForceActionCommand::ForceActionCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  parameters.at(0).get_to(sourceComparison);
  parameters.at(1).get_to(source);
  parameters.at(2).get_to(skill);
  parameters.at(3).get_to(target);
}

void ForceActionCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(sourceComparison);
  out.push_back(source);
  out.push_back(skill);
  out.push_back(target);
}

std::string ForceActionCommand::stringRep(const Database& db, const bool colored) const {
  std::string targetString;
  if (target == magic_enum::enum_integer(Target::Last)) {
    targetString = trNOOP("Last Target");
  } else if (target == magic_enum::enum_integer(Target::Random)) {
    targetString = trNOOP("Random");
  } else {
    targetString = rpgm::i18n::tr("Index") + " " + std::to_string(static_cast<long long>(target) + 1);
  }

  const auto subject = sourceComparison == SubjectComparisonSource::Enemy ? rpgm::TroopNameScope::label(db, 0, source) : db.actorNameOrId(source);
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Force Action") + COLON.data() + subject + ", " + db.skillNameOrId(skill) + ", " +
         targetString + ColorFormatter::popColor(colored);
}
