#include "Editor/EventCommands/Dialog_EnemyTransform.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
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
    ImGui::SetNextItemWidth(-1);

    auto preview = Database::instance()->troopMemberName(m_troopId, m_troopMemberSelection);
    if (m_troopMemberSelection >= 0) {
      preview = std::format("#{} {}", m_troopMemberSelection + 1, preview);
    }

    if (ImGui::BeginCombo("##enemy_transform_change_list", preview.c_str())) {
      for (int i = 0; i < 8; ++i) {
        auto name = Database::instance()->troopMemberName(m_troopId, i);
        if (i >= 0) {
          name = std::format("#{} {}", i + 1, name);
        }

        if (ImGui::Selectable(name.c_str(), i == m_troopMemberSelection)) {
          m_troopMemberSelection = i;
        }
      }
      ImGui::EndCombo();
    }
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
  m_command->troopMember = m_troopMemberSelection;
  m_command->enemy = m_enemy;
}
