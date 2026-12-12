#include "Editor/Events/Commands/Dialog_ChangeMapDisplayName.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeMapDisplayName::drawContents() {
  GroupBox operationGroupBox(trNOOP("Map Name Display"), "##change_map_display_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_map_display_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      ImGui::RadioButton(trNOOP("ON"), &m_checkIfOn, 0);
      ImGui::RadioButton(trNOOP("OFF"), &m_checkIfOn, 1);
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangeMapDisplayName::save() { m_command->checkIfOn = m_checkIfOn == 0 ? ValueControl::ON : ValueControl::OFF; }
