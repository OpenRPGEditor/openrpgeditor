#pragma once
#include "Database/Audio.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"

#include <format>

struct PlaySECommand final : IEventCommand {
  PlaySECommand() = default;
  explicit PlaySECommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~PlaySECommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Play_SE;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<PlaySECommand>(*this);
  }

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {audio.name()};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"audio.name"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  Audio audio;

  void visitReferences(CommandReference& ref) override {
    ref.audio(audio);
  }
};
