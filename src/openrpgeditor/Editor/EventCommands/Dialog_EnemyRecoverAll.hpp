#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/EnemyRecoverAll.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_EnemyRecoverAll : EventCommandDialog<EnemyRecoverAllCommand> {
  Dialog_EnemyRecoverAll() = delete;
  explicit Dialog_EnemyRecoverAll(const std::string& name, const std::shared_ptr<EnemyRecoverAllCommand>& cmd = nullptr, int troopId = 0)
  : EventCommandDialog(name, cmd, "EnemyRecoverAll", 32, 4)
  , m_troopId(troopId) {
    m_troopMemberSelection = m_command->troopMember;
    m_command->m_troopId = m_troopId;
  }

  void setTroopId(const int troopId) { m_troopId = troopId; }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_troopId = 0;
  int m_troopMemberSelection = 0;

  std::tuple<bool, bool> result;
};