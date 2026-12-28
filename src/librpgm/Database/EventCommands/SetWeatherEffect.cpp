#include "Database/EventCommands/SetWeatherEffect.hpp"

#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include <algorithm>
#include <cctype>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

SetWeatherEffectCommand::SetWeatherEffectCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  std::string eff;
  parameters.at(0).get_to(eff);
  effect = magic_enum::enum_cast<WeatherEffect>(eff, magic_enum::case_insensitive).value();
  parameters.at(1).get_to(power);
  parameters.at(2).get_to(duration);
  parameters.at(3).get_to(waitForCompletion);
}

std::string SetWeatherEffectCommand::effectName(WeatherEffect type) {
  std::string name(magic_enum::enum_name(type));
  std::ranges::transform(name, name.begin(), [](unsigned char letter) {
    return static_cast<char>(std::tolower(letter));
  });
  return name;
}

void SetWeatherEffectCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(effectName(effect));
  out.push_back(power);
  out.push_back(duration);
  out.push_back(waitForCompletion);
}

std::string SetWeatherEffectCommand::stringRep(const Database& db, const bool colored) const {

  std::string suffix;
  if (waitForCompletion) {
    suffix = ColorFormatter::getColor(FormatColor::Gray, colored) + " " + db.parentheses(trNOOP("Wait")) + ColorFormatter::popColor(colored);
  }

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Set Weather Effect") + COLON.data() + DecodeEnumName(effect) + ", " + std::to_string(power) +
         ", " + db.framesText(duration) + ColorFormatter::popColor(colored) + suffix;
}
