#include "Editor/Events/Commands/Dialog_ChangeSaveAccess.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeSaveAccess::drawContents() {
  GroupBox operationGroupBox(trNOOP("Save Access"), "##change_save_access_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_save_access_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      ImGui::RadioButton(trNOOP("OFF"), &isDisabled, 0);
      ImGui::RadioButton(trNOOP("ON"), &isDisabled, 1);
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangeSaveAccess::save() { m_command->access = isDisabled == 0 ? AccessMode::Disable : AccessMode::Enable; }
