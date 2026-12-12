#pragma once
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"
#include "Editor/Events/Commands/Groups/TargetActorGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeState.hpp"
#include "Database/State.hpp"

struct Dialog_ChangeState : EventCommandDialog<ChangeStateCommand> {
  Dialog_ChangeState() = delete;
  explicit Dialog_ChangeState(const std::string& name, const std::shared_ptr<ChangeStateCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeState", 29, 10) {
    m_stateBox.setup(m_command->state);
    m_operationGroup.setup(static_cast<int>(m_command->stateOp));
    m_actorGroup.setup(m_command->comparison, m_command->value);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  TargetActorGroup m_actorGroup;
  OperationGroup m_operationGroup{trNOOP("Add"), trNOOP("Remove")};
  GameObjectBox<StatePicker> m_stateBox;
};