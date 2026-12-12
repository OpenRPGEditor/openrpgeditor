#include "Editor/Events/Commands/Dialog_ShowBattleAnimation.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>
void Dialog_ShowBattleAnimation::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##show_battle_animation_enemy_group_box", {-1, 0});
  if (enemyGroupBox.begin()) {
    ImGui::BeginDisabled(m_targetAllEnemies);
    { m_enemyBox.draw(); }
    ImGui::EndDisabled();
    ImGui::Checkbox(trNOOP("Target all enemies in troop?"), &m_targetAllEnemies);
  }
  enemyGroupBox.end();
  GroupBox animationGroupBox(trNOOP("Animation"), "##show_battle_animation_animation_group_box", {-1, 0});
  if (animationGroupBox.begin()) {
    m_animationBox.draw();
  }
  animationGroupBox.end();
}

void Dialog_ShowBattleAnimation::save() {
  m_command->targetAllEnemies = m_targetAllEnemies;
  m_command->enemy = m_enemyBox.member();
  m_command->animation = m_animationBox.id();
}
