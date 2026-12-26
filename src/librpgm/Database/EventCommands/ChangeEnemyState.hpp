#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeEnemyStateCommand final : IEventCommand {
  ChangeEnemyStateCommand() = default;
  explicit ChangeEnemyStateCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeEnemyStateCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Enemy_State;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeEnemyStateCommand>(*this);
  }

  int troopMember{-1};
  PartyMemberOperation troopMemberOp{};
  int state{1};
  int m_troopId{0};

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::State, state);
  }
};