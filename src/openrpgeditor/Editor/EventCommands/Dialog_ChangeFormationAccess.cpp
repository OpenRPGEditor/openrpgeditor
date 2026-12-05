#include "Editor/EventCommands/Dialog_ChangeFormationAccess.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeFormationAccess::drawContents() {
  GroupBox operationGroupBox(trNOOP("Formation Access"), "##change_formation_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_formation_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      ImGui::RadioButton(trNOOP("OFF"), &isDisabled, 0);
      ImGui::RadioButton(trNOOP("ON"), &isDisabled, 1);
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangeFormationAccess::save() { m_command->access = isDisabled == 0 ? AccessMode::Disable : AccessMode::Enable; }
