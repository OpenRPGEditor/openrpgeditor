#pragma once
#include "Database/Enums.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeSkillCommand final : IEventCommand {
  ChangeSkillCommand() = default;
  explicit ChangeSkillCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeSkillCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Skill;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeSkillCommand>(*this);
  }

  ActorComparisonSource comparison = ActorComparisonSource::Fixed;
  int value{1};
  SkillOperation skillOp = SkillOperation::Learn;
  int skill{1};

  void visitReferences(CommandReference& ref) override {
    ref.field(comparison == ActorComparisonSource::Fixed ? SearchType::Actor : SearchType::Variable, value);
    ref.field(SearchType::Skill, skill);
  }
};
