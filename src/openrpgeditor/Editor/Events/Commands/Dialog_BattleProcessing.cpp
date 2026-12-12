#include "Editor/Events/Commands/Dialog_BattleProcessing.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "Database/Database.hpp"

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
    { m_troopBox.draw(); }
    ImGui::EndDisabled();
    ImGui::RadioButton(trNOOP("Designation with variable"), &m_type, 1);
    ImGui::Dummy({ImGui::GetFrameHeightWithSpacing(), ImGui::GetFrameHeightWithSpacing()});
    ImGui::SameLine();
    ImGui::BeginDisabled(m_type != 1);
    { m_variableBox.draw(); }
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
  m_command->id = m_troopBox.id();
  m_command->canEscape = m_canEscape;
  m_command->canLose = m_canLose;
}
