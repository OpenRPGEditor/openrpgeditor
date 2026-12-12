#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/EnemyRecoverAll.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Database/TroopMemberBox.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_EnemyRecoverAll : EventCommandDialog<EnemyRecoverAllCommand> {
  Dialog_EnemyRecoverAll() = delete;
  explicit Dialog_EnemyRecoverAll(const std::string& name, const std::shared_ptr<EnemyRecoverAllCommand>& cmd = nullptr, int troopId = 0)
  : EventCommandDialog(name, cmd, "EnemyRecoverAll", 32, 4)
  , m_troopId(troopId) {
    m_enemyBox.setTroopId(m_troopId);
    m_enemyBox.setup(m_command->troopMember);
    m_command->m_troopId = m_troopId;
  }

  void setTroopId(const int troopId) { m_troopId = troopId; }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_troopId = 0;
  TroopMemberBox m_enemyBox;

  std::tuple<bool, bool> result;
};