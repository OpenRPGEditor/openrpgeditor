#include "Editor/EventCommands/Dialog_ChangeEnemyTP.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ChangeEnemyTP::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##change_enemy_tp_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    m_enemyBox.draw();
  }
  enemyGroupBox.end();

  m_operationGroup.draw();
  m_operandGroup.draw();
}

void Dialog_ChangeEnemyTP::save() {
  m_command->troopMember = m_enemyBox.member();
  m_command->troopMemberOp = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->quantitySource = static_cast<QuantityChangeSource>(m_operandGroup.type());

  m_command->quantity = m_operandGroup.value();
}
