#include "Editor/Events/Commands/Dialog_ChangeEnemyState.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ChangeEnemyState::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##change_enemy_tp_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    m_enemyBox.draw();
  }
  enemyGroupBox.end();

  m_operationGroup.draw();

  GroupBox stateGroupBox(trNOOP("State"), "##change_enemy_state_state_group", {-1, 0});
  if (stateGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    std::string text = Database::instance()->stateNameAndId(m_stateBox.id());
    m_stateBox.draw();
  }
  stateGroupBox.end();
}

void Dialog_ChangeEnemyState::save() {
  m_command->troopMember = m_enemyBox.member();
  m_command->troopMemberOp = static_cast<PartyMemberOperation>(m_operationGroup.operation());
  m_command->state = m_stateBox.id();
}
