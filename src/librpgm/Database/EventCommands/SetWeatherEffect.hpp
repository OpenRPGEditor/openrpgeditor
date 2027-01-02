#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include <string>
#include <string_view>

struct SetWeatherEffectCommand final : IEventCommand {
  SetWeatherEffectCommand() = default;
  explicit SetWeatherEffectCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~SetWeatherEffectCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Set_Weather_Effect;
  }

  [[nodiscard]] static std::optional<WeatherEffect> stockEffect(std::string_view name);
  [[nodiscard]] static std::string effectName(WeatherEffect type);
  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<SetWeatherEffectCommand>(*this);
  }

  WeatherEffect effect{WeatherEffect::None};
  // With no stock effect selected a plugin can supply its own case-sensitive name.
  std::optional<std::string> customName;
  int power{0};
  int duration{0};
  bool waitForCompletion{false};
};
