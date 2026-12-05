#include "Editor/EventCommands/Dialog_ChangeEnemyState.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ChangeEnemyState::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##change_enemy_tp_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);

    auto preview = Database::instance()->troopMemberName(m_troopId, m_troopMemberSelection);
    if (m_troopMemberSelection >= 0) {
      preview = std::format("#{} {}", m_troopMemberSelection + 1, preview);
    }

    if (ImGui::BeginCombo("##enemy_recover_all_change_list", preview.c_str())) {
      for (int i = -1; i < 8; ++i) {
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
  enemyGroupBox.end();

  GroupBox operationGroupBox(trNOOP("Operation"), "##change_enemy_state_operation_group", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout stateOperationLayout("##change_enemy_state_operation_group_layout", {ImGui::GetContentRegionAvail().x, -1});
      stateOperationLayout.addStretch(0.33);
      ImGui::RadioButton(trNOOP("Add"), &m_troopMemberOp, 0);
      stateOperationLayout.addStretch(0.33);
      ImGui::RadioButton(trNOOP("Remove"), &m_troopMemberOp, 1);
      stateOperationLayout.addStretch(0.33);
    }
  }
  operationGroupBox.end();

  GroupBox stateGroupBox(trNOOP("State"), "##change_enemy_state_state_group", {-1, 0});
  if (stateGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    std::string text = Database::instance()->stateNameAndId(m_state);
    ImGui::PushID("##change_enemy_state_state_value");
    if (ImGui::EllipsesButton(text.c_str(), ImVec2{-1, 0})) {
      m_statePicker = StatePicker(Database::instance()->states->states(), m_state);
      m_statePicker->setOpen(true);
    }
    ImGui::PopID();
  }
  stateGroupBox.end();
}

void Dialog_ChangeEnemyState::save() {
  m_command->troopMember = m_troopMemberSelection;
  m_command->troopMemberOp = static_cast<PartyMemberOperation>(m_troopMemberOp);
  m_command->state = m_state;
}

void Dialog_ChangeEnemyState::drawPickers() {
  if (m_statePicker) {
    if (const auto [closed, confirmed] = m_statePicker->draw(); closed) {
      if (confirmed) {
        m_state = m_statePicker->selection();
      }
      m_statePicker.reset();
    }
  }
}