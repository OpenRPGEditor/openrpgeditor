#include "Editor/Events/Commands/Dialog_ChangeTransparency.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeTransparency::drawContents() {
  GroupBox operationGroupBox(trNOOP("Formation Access"), "##change_transparency_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_transparency_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      ImGui::RadioButton(trNOOP("ON"), &isDisabled, 0);
      ImGui::RadioButton(trNOOP("OFF"), &isDisabled, 1);
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangeTransparency::save() { m_command->transparency = isDisabled == 0 ? ValueControl::ON : ValueControl::OFF; }
