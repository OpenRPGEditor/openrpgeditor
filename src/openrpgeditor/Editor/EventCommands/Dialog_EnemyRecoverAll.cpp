#include "Editor/EventCommands/Dialog_EnemyRecoverAll.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_EnemyRecoverAll::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##enemy_recover_all_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    m_enemyBox.draw();
  }
  enemyGroupBox.end();
}

void Dialog_EnemyRecoverAll::save() { m_command->troopMember = m_enemyBox.member(); }
