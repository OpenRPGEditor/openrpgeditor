#pragma once
#include "Database/Enums.hpp"
#include "Database/EventCommands/IEventCommand.hpp"

struct ChangeGoldCommand final : IEventCommand {
  ChangeGoldCommand() = default;
  explicit ChangeGoldCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeGoldCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Gold;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeGoldCommand>(*this);
  }

  QuantityChangeOp operation = QuantityChangeOp::Increase;
  QuantityChangeSource operandSource = QuantityChangeSource::Constant;
  int operand = 1;

  void visitReferences(CommandReference& ref) override {
    if (operandSource == QuantityChangeSource::Variable) {
      ref.field(SearchType::Variable, operand);
    }
  }
};
