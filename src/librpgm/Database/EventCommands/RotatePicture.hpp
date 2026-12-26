#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct RotatePictureCommand final : IEventCommand {
  RotatePictureCommand() = default;
  explicit RotatePictureCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~RotatePictureCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Rotate_Picture;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<RotatePictureCommand>(*this);
  }

  int picture = 1;
  int rotation = 0;

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::PictureId, picture);
  }
};
