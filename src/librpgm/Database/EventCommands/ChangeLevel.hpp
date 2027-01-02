#pragma once
#include "Database/Enums.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeLevelCommand final : IEventCommand {
  ChangeLevelCommand() = default;
  explicit ChangeLevelCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeLevelCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Level;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeLevelCommand>(*this);
  }

  ActorComparisonSource comparison = ActorComparisonSource::Fixed;
  int value{1};
  QuantityChangeOp quantityOp = QuantityChangeOp::Increase;
  QuantityChangeSource quantitySource = QuantityChangeSource::Constant;
  int quantity{1};
  bool showLevelUp{false};

  void visitReferences(CommandReference& ref) override {
    ref.field(comparison == ActorComparisonSource::Fixed ? SearchType::Actor : SearchType::Variable, value);
    if (quantitySource == QuantityChangeSource::Variable) {
      ref.field(SearchType::Variable, quantity);
    }
  }
};