#include "Editor/Events/Commands/Dialog_ChangeEnemyMP.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>
void Dialog_ChangeEnemyMP::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##change_enemy_mp_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    m_enemyBox.draw();
  }
  enemyGroupBox.end();

  m_operationGroup.draw();
  m_operandGroup.draw();
}

void Dialog_ChangeEnemyMP::save() {
  m_command->troopMember = m_enemyBox.member();
  m_command->troopMemberOp = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->quantitySource = static_cast<QuantityChangeSource>(m_operandGroup.type());

  m_command->quantity = m_operandGroup.value();
}
