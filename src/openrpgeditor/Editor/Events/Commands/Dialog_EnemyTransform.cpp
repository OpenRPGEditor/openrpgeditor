#include "Editor/Events/Commands/Dialog_EnemyTransform.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_EnemyTransform::drawPickers() {
  if (m_enemyPicker) {
    if (const auto [closed, confirmed] = m_enemyPicker->draw(); closed) {
      if (confirmed) {
        m_enemy = m_enemyPicker->selection();
        m_enemyPicker.reset();
      }
    }
  }
}
void Dialog_EnemyTransform::drawContents() {
  GroupBox memberGroupBox(trNOOP("Enemy"), "##enemy_transform_member_group", {-1, 0});
  if (memberGroupBox.begin()) {
    m_enemyBox.draw();
  }
  memberGroupBox.end();

  GroupBox enemyGroupBox(trNOOP("Transform to"), "##enemy_transform_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    ImGui::PushID("##enemy_transform_selection");
    if (ImGui::Button(Database::instance()->enemyNameAndId(m_enemy).c_str(), ImVec2{-1, 0})) {
      m_enemyPicker = EnemyPicker(Database::instance()->enemies->enemies(), m_enemy);
      m_enemyPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  enemyGroupBox.end();
}

void Dialog_EnemyTransform::save() {
  m_command->troopMember = m_enemyBox.member();
  m_command->enemy = m_enemy;
}
