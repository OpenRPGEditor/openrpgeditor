#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeGold.hpp"
#include "Database/EventCommands/EnemyAppear.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_EnemyAppear : EventCommandDialog<EnemyAppearCommand> {
  Dialog_EnemyAppear() = delete;
  explicit Dialog_EnemyAppear(const std::string& name, const std::shared_ptr<EnemyAppearCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "EnemyAppear", 32, 4)
  , m_troopId(troopId) {
    m_troopMemberSelection = m_command->troopMember;
    m_command->m_troopId = m_troopId;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_troopId = 0;
  int m_troopMemberSelection;
};