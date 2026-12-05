#include "Editor/EventCommands/Dialog_ControlTimer.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ControlTimer::drawContents() {
  GroupBox operationGroup(trNOOP("Operation"), "##control_timer_operation_group", {-1, 0});
  if (operationGroup.begin()) {
    {
      ImGui::HBoxLayout operationLayout("##control_timer_operation_group_layout", {ImGui::GetContentRegionAvail().x, 0});
      operationLayout.addStretch(0.5);
      ImGui::RadioButton(trNOOP("Start"), &m_operation, 0);
      operationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("Stop"), &m_operation, 1);
      operationLayout.addStretch(0.5);
    }
  }
  operationGroup.end();
  layout().addStretch();
  GroupBox timeGroup(trNOOP("Time"), "##control_timer_time_group", {-1, 0});
  if (timeGroup.begin()) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .5f);
    if (ImGui::SpinInt("##control_timer_time_group_minutes", &m_minute, 1, 5, trNOOP("%2d min"))) {
      m_minute = std::clamp(m_minute, 0, 99);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##control_timer_time_group_seconds", &m_second, 1, 5, trNOOP("%2d sec"))) {
      m_second = std::clamp(m_second, 0, 59);
    }
  }
  timeGroup.end();
}

void Dialog_ControlTimer::save() {
  m_command->control = static_cast<TimerControl>(m_operation);
  m_command->seconds = (m_minute * 60) + m_second;
}
