#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeProfileCommand final : IEventCommand {
  ChangeProfileCommand() = default;
  explicit ChangeProfileCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeProfileCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Profile;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  [[nodiscard]] std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeProfileCommand>(*this);
  }

  int actor = 1;
  std::string profile;

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {profile};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"profile"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Actor, actor);
    ref.text(profile);
  }
};
