#pragma once
#include "Database/EventCommands/CommandReference.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include <format>

struct BattleProcessingCommand final : IEventCommand {
  BattleProcessingCommand() = default;
  explicit BattleProcessingCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~BattleProcessingCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Battle_Processing;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  BattleProcessType type = BattleProcessType::Direct_designation;
  int id{1};
  bool canEscape{false};
  bool canLose{false};

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<BattleProcessingCommand>(*this);
  }

  void visitReferences(CommandReference& ref) override {
    if (type == BattleProcessType::Direct_designation) {
      ref.field(SearchType::Troop, id);
    } else if (type == BattleProcessType::Designation_with_variables) {
      ref.field(SearchType::Variable, id);
    }
  }
};

struct IfWinCommand final : IEventCommand {
  IfWinCommand() = default;

  explicit IfWinCommand(const std::optional<int>& indent)
  : IEventCommand(indent) {}

  ~IfWinCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::If_Win;
  }

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<IfWinCommand>(*this);
  }
};

struct IfEscapeCommand final : IEventCommand {
  IfEscapeCommand() = default;

  explicit IfEscapeCommand(const std::optional<int>& indent)
  : IEventCommand(indent) {}

  ~IfEscapeCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::If_Escape;
  }

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<IfEscapeCommand>(*this);
  }
};

struct IfLoseCommand final : IEventCommand {
  IfLoseCommand() = default;

  explicit IfLoseCommand(const std::optional<int>& indent)
  : IEventCommand(indent) {}

  ~IfLoseCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::If_Lose;
  }

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<IfLoseCommand>(*this);
  }
};

struct EndBattleProcessingCommand final : IEventCommand {
  EndBattleProcessingCommand() = default;

  explicit EndBattleProcessingCommand(const std::optional<int>& indent)
  : IEventCommand(indent) {}

  ~EndBattleProcessingCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::End_del_Battle_Processing;
  }

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<EndBattleProcessingCommand>(*this);
  }
};