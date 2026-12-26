#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeNicknameCommand final : IEventCommand {
  ChangeNicknameCommand() = default;
  explicit ChangeNicknameCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeNicknameCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Nickname;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeNicknameCommand>(*this);
  }

  int actor{1};
  std::string nick;

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {nick};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"nick"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Actor, actor);
    ref.text(nick);
  }
};
