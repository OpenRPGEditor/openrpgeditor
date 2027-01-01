#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ChangeActorImageCommand final : IEventCommand {
  ChangeActorImageCommand() = default;
  explicit ChangeActorImageCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ChangeActorImageCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Change_Actor_Images;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ChangeActorImageCommand>(*this);
  }

  int actor{1};
  std::string charPicture;
  int charIndex{0};
  std::string facePicture;
  int faceIndex{0};
  std::string battlerPicture;

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {charPicture, facePicture, battlerPicture};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"charPicture", "facePicture", "battlerPicture"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Actor, actor);
  }
};
