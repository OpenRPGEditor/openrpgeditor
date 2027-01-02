#pragma once
#include "Database/Enums.hpp"
#include "Database/EventCommands/IEventCommand.hpp"

struct ChangeWeaponsCommand final : IEventCommand {
  ChangeWeaponsCommand() = default;
  explicit ChangeWeaponsCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);

  ~ChangeWeaponsCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Weapons;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeWeaponsCommand>(*this);
  }

  int item{1};
  QuantityChangeOp operation = QuantityChangeOp::Increase;
  QuantityChangeSource operandSource = QuantityChangeSource::Constant;
  int operand{1};
  bool includeEquipment{false};

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Weapons, item);
    if (operandSource == QuantityChangeSource::Variable) {
      ref.field(SearchType::Variable, operand);
    }
  }
};
