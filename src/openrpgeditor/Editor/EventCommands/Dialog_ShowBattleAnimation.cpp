#include "Editor/EventCommands/Dialog_ShowBattleAnimation.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>
void Dialog_ShowBattleAnimation::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##show_battle_animation_enemy_group_box", {-1, 0});
  if (enemyGroupBox.begin()) {
    ImGui::BeginDisabled(m_targetAllEnemies);
    {
      ImGui::SetNextItemWidth(-1);
      if (ImGui::BeginCombo("##show_battle_animation_enemy_combo", m_targetAllEnemies ? "" : std::format("#{} {}", m_enemy + 1, Database::instance()->troopMemberName(m_troop, m_enemy)).c_str())) {
        for (int i = 0; i < 8; ++i) {
          const auto selected = i == m_enemy;
          if (ImGui::Selectable(std::format("#{} {}", i + 1, Database::instance()->troopMemberName(m_troop, m_enemy)).c_str(), selected)) {
            m_enemy = i;
          }
          if (selected) {
            ImGui::SetItemDefaultFocus();
          }
        }
        ImGui::EndCombo();
      }
    }
    ImGui::EndDisabled();
    ImGui::Checkbox(trNOOP("Target all enemies in troop?"), &m_targetAllEnemies);
  }
  enemyGroupBox.end();
  GroupBox animationGroupBox(trNOOP("Animation"), "##show_battle_animation_animation_group_box", {-1, 0});
  if (animationGroupBox.begin()) {
    if (ImGui::EllipsesButton(Database::instance()->animationNameAndId(m_animation).c_str(), {-1, 0})) {
      m_animationPicker.emplace(Database::instance()->animations->animations(), m_animation);
      m_animationPicker->setOpen(true);
    }
  }
  animationGroupBox.end();
}

void Dialog_ShowBattleAnimation::save() {
  m_command->targetAllEnemies = m_targetAllEnemies;
  m_command->enemy = m_enemy;
  m_command->animation = m_animation;
}

void Dialog_ShowBattleAnimation::drawPickers() {
  if (m_animationPicker) {
    if (const auto [closed, confirmed] = m_animationPicker->draw(); closed) {
      if (confirmed) {
        m_animation = m_animationPicker->selection();
      }
      m_animationPicker.reset();
    }
  }
}