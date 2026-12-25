#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct EnemyRecoverAllCommand final : IEventCommand {
  EnemyRecoverAllCommand() = default;
  explicit EnemyRecoverAllCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~EnemyRecoverAllCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Enemy_Recover_All;
  }

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<EnemyRecoverAllCommand>(*this);
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  int troopMember{-1};

  int m_troopId = 0;
};