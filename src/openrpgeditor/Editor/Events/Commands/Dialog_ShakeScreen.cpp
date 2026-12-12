#include "Editor/Events/Commands/Dialog_ShakeScreen.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ShakeScreen::drawContents() {
  {
    ImGui::HBoxLayout screenInnerLayout("##shake_screen_inner_layout");
    GroupBox powerGroup(trNOOP("Power"), "##shake_screen_power", {screenInnerLayout.addWidget(1.f), 0});
    if (powerGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderInt("##shake_screen_power_int", &m_power, 1, 9)) {
        m_power = std::clamp(m_power, 1, 9);
      }
    }
    powerGroup.end();
    GroupBox speedGroup(trNOOP("Speed"), "##shake_screen_speed", {screenInnerLayout.addWidget(1.f), 0});
    if (speedGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SliderInt("##shake_screen_speed_int", &m_speed, 1, 9)) {
        m_speed = std::clamp(m_speed, 1, 9);
      }
    }
    speedGroup.end();
  }
  m_durationGroup.draw();
}

void Dialog_ShakeScreen::save() {
  m_command->power = m_power;
  m_command->speed = m_speed;
  m_command->duration = m_durationGroup.duration();
  m_command->waitForCompletion = m_durationGroup.waitForCompletion();
}
