#pragma once
#include "Database/Audio.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeVehicleBGMCommand final : IEventCommand {
  ChangeVehicleBGMCommand() = default;
  explicit ChangeVehicleBGMCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeVehicleBGMCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Vehicle_BGM;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeVehicleBGMCommand>(*this);
  }

  VehicleType vehicle = VehicleType::Boat;
  Audio bgm;

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {bgm.name()};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"bgm.name"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override {
    ref.audio(bgm);
  }
};
