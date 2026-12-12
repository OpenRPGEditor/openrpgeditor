#include "Editor/Events/Commands/Dialog_ControlSelfSwitch.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/App/Log.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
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

  m_operationGroup.draw();
}

void Dialog_ControlSelfSwitch::save() {
  m_command->selfSw = m_selfSw;
  m_command->turnOff = static_cast<ValueControl>(m_operationGroup.operation());
}
