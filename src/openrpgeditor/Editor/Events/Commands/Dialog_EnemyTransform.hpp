#pragma once
#include "Database/Enemies.hpp"
#include "Database/EventCommands/EnemyTransform.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Database/TroopMemberBox.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_EnemyTransform : EventCommandDialog<EnemyTransformCommand> {
  Dialog_EnemyTransform() = delete;
  explicit Dialog_EnemyTransform(const std::string& name, const std::shared_ptr<EnemyTransformCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "EnemyAppear", 32, 4)
  , m_troopId(troopId) {
    m_enemyBox.setTroopId(m_troopId);
    m_enemy = m_command->enemy;
    m_enemyBox.setup(m_command->troopMember);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  TroopMemberBox m_enemyBox{false};
  int m_enemy = 1;
  int m_troopId = 0;

  std::optional<EnemyPicker> m_enemyPicker;
  std::tuple<bool, bool> result;
};