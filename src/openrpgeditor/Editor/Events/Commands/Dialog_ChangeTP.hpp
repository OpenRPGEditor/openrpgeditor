#pragma once
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"
#include "Editor/Events/Commands/Groups/TargetActorGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeTP.hpp"

struct Dialog_ChangeTP : EventCommandDialog<ChangeTPCommand> {
  Dialog_ChangeTP() = delete;
  explicit Dialog_ChangeTP(const std::string& name, const std::shared_ptr<ChangeTPCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeTP", 29, 11) {
    m_actorGroup.setup(m_command->comparison, m_command->value);
    m_operationGroup.setup(static_cast<int>(m_command->quantityOp));
    m_operandGroup.setup(m_command->quantitySource, m_command->quantity);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  TargetActorGroup m_actorGroup;
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup{1, 100};
};