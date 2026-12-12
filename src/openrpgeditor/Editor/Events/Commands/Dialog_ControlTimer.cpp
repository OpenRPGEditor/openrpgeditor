#include "Editor/Events/Commands/Dialog_ControlTimer.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ControlTimer::drawContents() {
  m_operationGroup.draw();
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
  m_command->control = static_cast<TimerControl>(m_operationGroup.operation());
  m_command->seconds = (m_minute * 60) + m_second;
}
