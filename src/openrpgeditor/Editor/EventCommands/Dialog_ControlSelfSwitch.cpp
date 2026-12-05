#include "Editor/EventCommands/Dialog_ControlSelfSwitch.hpp"

#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "Editor/Log.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "imgui.h"

#include <imgui_internal.h>

void Dialog_ControlSelfSwitch::drawContents() {
  GroupBox selfSwitchGroup(trNOOP("Self Switch"), "##control_self_switch_self_switch_group", {-1, 0});
  if (selfSwitchGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("###control_self_switch_self_switch_list", m_selfSw.c_str())) {
      for (const auto self : {"A", "B", "C", "D"}) {
        const bool selected = self == m_selfSw;
        if (ImGui::Selectable(self, self == m_selfSw)) {
          m_selfSw = self;
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  selfSwitchGroup.end();

  GroupBox operationGroup(trNOOP("Operation"), "##control_self_switch_self_operation_group", {-1, 0});
  if (operationGroup.begin()) {
    {
      ImGui::HBoxLayout selfOperationLayout("##control_self_switch_self_operation_group_layout", ImGui::GetContentRegionAvail(), 0.f);
      selfOperationLayout.addStretch(0.5f);
      ImGui::RadioButton(trNOOP("ON"), &m_turnOff, 0);
      selfOperationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("OFF"), &m_turnOff, 1);
      selfOperationLayout.addStretch(0.5f);
    }
  }
  operationGroup.end();
}

void Dialog_ControlSelfSwitch::save() {
  m_command->selfSw = m_selfSw;
  m_command->turnOff = static_cast<ValueControl>(m_turnOff);
}
