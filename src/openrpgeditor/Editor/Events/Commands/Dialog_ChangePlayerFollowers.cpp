#include "Editor/Events/Commands/Dialog_ChangePlayerFollowers.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangePlayerFollowers::drawContents() {
  GroupBox operationGroupBox(trNOOP("Player Followers"), "##change_player_followers_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_player_followers_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      ImGui::RadioButton(trNOOP("ON"), &m_checkIfOn, 0);
      ImGui::RadioButton(trNOOP("OFF"), &m_checkIfOn, 1);
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangePlayerFollowers::save() { m_command->followersEnabled = m_checkIfOn == 0 ? ValueControl::ON : ValueControl::OFF; }
