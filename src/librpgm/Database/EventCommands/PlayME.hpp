#pragma once
#include "Database/Audio.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct PlayMECommand final : IEventCommand {
  PlayMECommand() = default;
  explicit PlayMECommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~PlayMECommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Play_ME;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<PlayMECommand>(*this);
  }

  Audio me;

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {me.name()};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"me.name"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override {
    ref.audio(me);
  }
};
