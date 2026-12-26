#pragma once
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ControlVariables : IEventCommand {
  ControlVariables() {};
  explicit ControlVariables(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ControlVariables() override {};

  [[nodiscard]] EventCode code() const override {
    return EventCode::Control_Variables;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;
  [[nodiscard]] std::string variableFormat(const std::string& text, bool colored) const;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ControlVariables>(*this);
  }

  void visitReferences(CommandReference& ref) override;

  int start{1};
  int end{1};
  VariableControlOperation operation = VariableControlOperation::_set__del_Set;
  VariableControlOperand operand = VariableControlOperand::Constant;
  int constant{0};
  int variable{0};

  struct {
    int min{0};
    int max{0};
  } random;

  struct {
    GameDataType type = GameDataType::Other;

    union {
      OtherDataSource otherSource;
      int value{0};
    };

    union {
      ActorDataSource actorSource;
      EnemyDataSource enemySource;
      CharacterDataSource characterSource;
      int rawSource{0};
    };
  } gameData;

  std::string script{};
  int m_troopId{0};

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    if (operand == VariableControlOperand::Script) {
      return {script};
    }

    return {};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    if (operand == VariableControlOperand::Script) {
      return {"script"};
    }
    return {};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return operand == VariableControlOperand::Script;
  }
};