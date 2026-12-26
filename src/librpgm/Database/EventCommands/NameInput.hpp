#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct NameInputCommand final : IEventCommand {
  NameInputCommand() = default;
  explicit NameInputCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~NameInputCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Name_Input_Processing;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  [[nodiscard]] std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<NameInputCommand>(*this);
  }

  int actorId{1};
  int maxChar{8};

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Actor, actorId);
  }
};
