#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ShowBalloonIconCommand final : IEventCommand {
  ShowBalloonIconCommand() = default;
  explicit ShowBalloonIconCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ShowBalloonIconCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Show_Balloon_Icon;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ShowBalloonIconCommand>(*this);
  }

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Event, id);
  }

  int id = -1;
  BalloonIcon index = BalloonIcon::Exclamation;
  bool waitForCompletion = false;
};
