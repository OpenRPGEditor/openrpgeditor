#include "Editor/Events/Commands/Dialog_EnemyAppear.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_EnemyAppear::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##enemy_appear_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    m_enemyBox.draw();
  }
  enemyGroupBox.end();
}

void Dialog_EnemyAppear::save() { m_command->troopMember = m_enemyBox.member(); }
