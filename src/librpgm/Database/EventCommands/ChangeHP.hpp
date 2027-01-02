#pragma once
#include "Database/Enums.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeHPCommand final : IEventCommand {
  ChangeHPCommand() = default;
  explicit ChangeHPCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeHPCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_HP;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeHPCommand>(*this);
  }

  ActorComparisonSource comparison = ActorComparisonSource::Fixed;
  int value{1};
  QuantityChangeOp quantityOp = QuantityChangeOp::Increase;
  QuantityChangeSource quantitySource = QuantityChangeSource::Constant;
  int quantity{1};
  bool allowKnockout{false};

  void visitReferences(CommandReference& ref) override {
    ref.field(comparison == ActorComparisonSource::Fixed ? SearchType::Actor : SearchType::Variable, value);
    if (quantitySource == QuantityChangeSource::Variable) {
      ref.field(SearchType::Variable, quantity);
    }
  }
};