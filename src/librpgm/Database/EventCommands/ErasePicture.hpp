#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ErasePictureCommand final : IEventCommand {
  ErasePictureCommand() = default;
  explicit ErasePictureCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ErasePictureCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Erase_Picture;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ErasePictureCommand>(*this);
  }

  int picture = 1;

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::PictureId, picture);
  }
};
