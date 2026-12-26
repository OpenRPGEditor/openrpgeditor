#pragma once
#include "Database/EventCommands/IEventCommand.hpp"

struct InputNumberCommand final : IEventCommand {
  InputNumberCommand() = default;
  explicit InputNumberCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~InputNumberCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Input_Number;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<InputNumberCommand>(*this);
  }

  int variable = 1;
  int digits = 1;

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Variable, variable);
  }
};
