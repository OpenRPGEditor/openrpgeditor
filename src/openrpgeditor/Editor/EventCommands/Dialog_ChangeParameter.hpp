#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/OperandGroup.hpp"
#include "Editor/EventCommands/Groups/OperationGroup.hpp"
#include "Editor/EventCommands/Groups/TargetActorGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeParameter.hpp"

struct Dialog_ChangeParameter : EventCommandDialog<ChangeParameterCommand> {
  Dialog_ChangeParameter() = delete;
  explicit Dialog_ChangeParameter(const std::string& name, const std::shared_ptr<ChangeParameterCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeParameter", 29, 13) {
    m_actorGroup.setup(m_command->comparison, m_command->value);
    m_operationGroup.setup(static_cast<int>(m_command->quantityOp));
    m_operandGroup.setup(m_command->quantitySource, m_command->quantity);
    m_parameterSource = static_cast<int>(m_command->param);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  TargetActorGroup m_actorGroup;
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup;
  int m_parameterSource;

  std::tuple<bool, bool> m_result;
};