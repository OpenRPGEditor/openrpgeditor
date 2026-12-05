#pragma once
#include "Database/EventCommands/ChangeEnemyState.hpp"
#include "Database/States.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/OperationGroup.hpp"

struct Dialog_ChangeEnemyState : EventCommandDialog<ChangeEnemyStateCommand> {
  Dialog_ChangeEnemyState() = delete;
  explicit Dialog_ChangeEnemyState(const std::string& name, const std::shared_ptr<ChangeEnemyStateCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ChangeEnemyState", 29, 9)
  , m_troopId(troopId) {
    m_troopMemberSelection = m_command->troopMember;
    m_operationGroup.setup(static_cast<int>(m_command->troopMemberOp));
    m_state = m_command->state;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup{trNOOP("Add"), trNOOP("Remove")};
  int m_troopId;
  int m_troopMemberSelection;
  int m_state;

  std::optional<StatePicker> m_statePicker;
};