#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeClassCommand final : IEventCommand {
  ChangeClassCommand() = default;
  explicit ChangeClassCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeClassCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Class;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeClassCommand>(*this);
  }

  int actor{1};
  int classId{1};
  bool saveLevel{false};

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Actor, actor);
    ref.field(SearchType::Class, classId);
  }
};