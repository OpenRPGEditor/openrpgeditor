#pragma once
#include "Database/Animation.hpp"
#include "Database/Class.hpp"
#include "Database/EventCommands/ShowBattleAnimation.hpp"
#include "Editor/CommonUI/GameObjectBox.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/TroopMemberBox.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ShowBattleAnimation : EventCommandDialog<ShowBattleAnimationCommand> {
  Dialog_ShowBattleAnimation() = delete;
  explicit Dialog_ShowBattleAnimation(const std::string& name, const std::shared_ptr<ShowBattleAnimationCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ShowBattleAnimation", 36, 8)
  , m_troop(troopId) {
    m_enemyBox.setTroopId(m_troop);
    m_enemyBox.setup(m_command->enemy);
    m_animationBox.setup(m_command->animation);
    m_targetAllEnemies = m_command->targetAllEnemies;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_troop{0};
  bool m_targetAllEnemies;
  GameObjectBox<AnimationPicker> m_animationBox;
  TroopMemberBox m_enemyBox{false};
};