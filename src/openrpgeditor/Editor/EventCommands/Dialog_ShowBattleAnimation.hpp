#pragma once
#include "Database/Animation.hpp"
#include "Database/Class.hpp"
#include "Database/EventCommands/ShowBattleAnimation.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ShowBattleAnimation : EventCommandDialog<ShowBattleAnimationCommand> {
  Dialog_ShowBattleAnimation() = delete;
  explicit Dialog_ShowBattleAnimation(const std::string& name, const std::shared_ptr<ShowBattleAnimationCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ShowBattleAnimation", 36, 8)
  , m_troop(troopId) {
    m_enemy = m_command->enemy;
    m_animation = m_command->animation;
    m_targetAllEnemies = m_command->targetAllEnemies;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_troop{0};
  bool m_targetAllEnemies;
  int m_animation;
  int m_enemy;

  std::optional<AnimationPicker> m_animationPicker;
};