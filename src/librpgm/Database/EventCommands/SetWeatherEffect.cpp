#include "Database/EventCommands/SetWeatherEffect.hpp"

#include "Database/ColorFormatter.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Utils/Translation.hpp"
#include <algorithm>
#include <cctype>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>

SetWeatherEffectCommand::SetWeatherEffectCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters)
: IEventCommand(indent) {
  const auto& name = parameters.at(0).get_ref<const std::string&>();
  if (const auto stock = stockEffect(name)) {
    effect = *stock;
  } else {
    customName = name;
  }

  parameters.at(1).get_to(power);
  parameters.at(2).get_to(duration);
  parameters.at(3).get_to(waitForCompletion);
}

std::optional<WeatherEffect> SetWeatherEffectCommand::stockEffect(std::string_view name) {
  const auto type = magic_enum::enum_cast<WeatherEffect>(name, magic_enum::case_insensitive);
  if (type && effectName(*type) == name) {
    return type;
  }

  return std::nullopt;
}

std::string SetWeatherEffectCommand::effectName(WeatherEffect type) {
  std::string name(magic_enum::enum_name(type));
  std::ranges::transform(name, name.begin(), [](unsigned char letter) {
    return static_cast<char>(std::tolower(letter));
  });
  return name;
}

void SetWeatherEffectCommand::serializeParameters(nlohmann::ordered_json& out) const {
  out.push_back(effect == WeatherEffect::None && customName ? *customName : effectName(effect));
  out.push_back(power);
  out.push_back(duration);
  out.push_back(waitForCompletion);
}

std::string SetWeatherEffectCommand::stringRep([[maybe_unused]] const Database& db, const bool colored) const {
  const auto name = effect == WeatherEffect::None && customName ? *customName : DecodeEnumName(effect);
  std::string suffix;
  if (waitForCompletion) {
    suffix = ColorFormatter::getColor(FormatColor::Gray, colored) + " " + Database::parentheses(trNOOP("Wait")) + ColorFormatter::popColor(colored);
  }

  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + trNOOP("Set Weather Effect") + COLON.data() + name + ", " + std::to_string(power) + ", " +
         Database::framesText(duration) + ColorFormatter::popColor(colored) + suffix;
}
