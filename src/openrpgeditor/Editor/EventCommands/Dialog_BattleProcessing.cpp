#include "Editor/EventCommands/Dialog_BattleProcessing.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <Database/Database.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_BattleProcessing::drawContents() {
  GroupBox troopGroupBox(trNOOP("Troop"), "##battle_processing_troop_group_box", {-1, 0});
  if (troopGroupBox.begin()) {
    ImGui::RadioButton(trNOOP("Direct designation"), &m_type, 0);
    ImGui::Dummy({ImGui::GetFrameHeightWithSpacing(), ImGui::GetFrameHeightWithSpacing()});
    ImGui::SameLine();
    ImGui::BeginDisabled(m_type != 0);
    {
      if (ImGui::EllipsesButton(m_type == 0 ? Database::instance()->troopNameOrId(m_id).c_str() : "##battle_processing_troop_direct", {-1, 0})) {
        m_enemyPicker = TroopPicker(Database::instance()->troops->troops(), m_id);
        m_enemyPicker->setOpen(true);
      }
    }
    ImGui::EndDisabled();
    ImGui::RadioButton(trNOOP("Designation with variable"), &m_type, 1);
    ImGui::Dummy({ImGui::GetFrameHeightWithSpacing(), ImGui::GetFrameHeightWithSpacing()});
    ImGui::SameLine();
    ImGui::BeginDisabled(m_type != 1);
    {
      if (ImGui::EllipsesButton(m_type == 1 ? Database::instance()->variableNameAndId(m_varSelection).c_str() : "##battle_processing_troop_variable", {-1, 0})) {
        m_variablePicker = VariableSwitchPicker(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_varSelection);
        m_variablePicker->setOpen(true);
      }
    }
    ImGui::EndDisabled();
    ImGui::RadioButton(trNOOP("Same as Random Encounter"), &m_type, 2);
  }
  troopGroupBox.end();
}

void Dialog_BattleProcessing::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  ImGui::Checkbox(trNOOP("Can Escape"), &m_canEscape);
  layout.addStretch();
  ImGui::Checkbox(trNOOP("Can Lose"), &m_canLose);
}

void Dialog_BattleProcessing::save() {
  m_command->type = static_cast<BattleProcessType>(m_type);
  m_command->id = m_id;
  m_command->canEscape = m_canEscape;
  m_command->canLose = m_canLose;
}

void Dialog_BattleProcessing::drawPickers() {
  if (m_enemyPicker) {
    if (const auto [closed, confirmed] = m_enemyPicker->draw(); closed) {
      if (confirmed) {
        m_id = m_enemyPicker->selection();
      }
      m_enemyPicker.reset();
    }
  }

  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_varSelection = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
}