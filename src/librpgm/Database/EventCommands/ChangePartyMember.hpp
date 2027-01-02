#pragma once
#include "Database/Enums.hpp"
#include "Database/EventCommands/IEventCommand.hpp"

struct ChangePartyMemberCommand final : IEventCommand {
  ChangePartyMemberCommand() = default;
  explicit ChangePartyMemberCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangePartyMemberCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Party_Member;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangePartyMemberCommand>(*this);
  }

  int member = 1;
  PartyMemberOperation operation = PartyMemberOperation::Add;
  bool initialize = false;

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Actor, member);
  }
};