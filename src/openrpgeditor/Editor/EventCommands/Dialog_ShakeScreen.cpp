#include "Editor/EventCommands/Dialog_ShakeScreen.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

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
  GroupBox durationGroupBox(trNOOP("Duration"), "##shake_screen_duration_group", {-1, 0});
  if (durationGroupBox.begin()) {
    {
      ImGui::HBoxLayout pictureDurationLayout("##move_picture_duration_layout", {-1, 0});
      // The spinbox takes whatever the checkbox doesn't need, so it adapts to the label in every language
      const float width = pictureDurationLayout.addWidget(1.f);
      ImGui::BeginChild("##shake_screen_duration", {0, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize,
                        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NavFlattened);
      {
        ImGui::SetNextItemWidth(width);
        if (ImGui::SpinInt("##shake_screen_duration", &m_duration, 1, 100, trNOOP("%d frames (1/60 sec)"))) {
          m_duration = std::clamp(m_duration, 1, 999);
        }
      }
      ImGui::EndChild();
      ImGui::Checkbox(trNOOP("Wait for Completion"), &m_waitForCompletion);
    }
  }
  durationGroupBox.end();
}

void Dialog_ShakeScreen::save() {
  m_command->power = m_power;
  m_command->speed = m_speed;
  m_command->duration = m_duration;
  m_command->waitForCompletion = m_waitForCompletion;
}
