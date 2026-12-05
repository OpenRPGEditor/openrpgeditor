#pragma once
#include "Database/EventCommands/ChangeEnemyMP.hpp"
#include "Database/Troops.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ChangeEnemyMP : EventCommandDialog<ChangeEnemyMPCommand> {
  Dialog_ChangeEnemyMP() = delete;
  explicit Dialog_ChangeEnemyMP(const std::string& name, const std::shared_ptr<ChangeEnemyMPCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ChangeEnemyMP", 29, 10)
  , m_troopId(troopId) {
    m_troopMemberSelection = m_command->troopMember;
    m_troopMemberOp = static_cast<int>(m_command->troopMemberOp);
    m_quantitySource = static_cast<int>(m_command->quantitySource);

    if (m_command->quantitySource == QuantityChangeSource::Variable)
      m_quantityVar = m_command->quantity;
    else
      m_quantity = m_command->quantity;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_troopId{0};
  int m_troopMemberSelection;
  int m_troopMemberOp;
  int m_quantitySource;
  int m_quantity{1};
  int m_quantityVar{1};

  std::optional<TroopPicker> m_actorPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
};