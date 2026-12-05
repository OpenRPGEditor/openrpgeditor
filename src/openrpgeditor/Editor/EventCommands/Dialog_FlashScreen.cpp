#include "Editor/EventCommands/Dialog_FlashScreen.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>
void Dialog_FlashScreen::drawContents() {
  GroupBox colorToneGroupBox(trNOOP("Flash Color"), "##flash_screen_color_color_group", {-1, 0});
  if (colorToneGroupBox.begin()) {
    m_colorPicker.draw();
  }
  colorToneGroupBox.end();
  GroupBox durationGroupBox(trNOOP("Duration"), "##flash_screen_duration_group", {-1, 0});
  if (durationGroupBox.begin()) {
    {
      ImGui::HBoxLayout pictureDurationLayout("##move_picture_duration_layout", {-1, 0});
      // We need to calculate the spinbox size based on the text size for the following checkbox, this allows us to dynamically accommodate languages
      const auto checkboxLabel = trNOOP("Wait for Completion");
      const auto width = ImGui::GetContentRegionAvail().x - (ImGui::CalcTextSize(checkboxLabel).x + ImGui::GetFrameHeightWithSpacing() + (ImGui::GetStyle().FramePadding.x * 2));
      ImGui::BeginChild("##flash_screen_duration", {0, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize,
                        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NavFlattened);
      {
        ImGui::SetNextItemWidth(width);
        if (ImGui::SpinInt("##flash_screen_duration", &m_duration, 1, 100, trNOOP("%d frames (1/60 sec)"))) {
          m_duration = std::clamp(m_duration, 1, 999);
        }
      }
      ImGui::EndChild();
      ImGui::Checkbox(checkboxLabel, &m_waitForCompletion);
    }
  }
  durationGroupBox.end();
}

void Dialog_FlashScreen::save() {
  m_command->color.r = m_colorPicker.r();
  m_command->color.g = m_colorPicker.g();
  m_command->color.b = m_colorPicker.b();
  m_command->color.intensity = m_colorPicker.intensity();
  m_command->duration = m_duration;
  m_command->waitForCompletion = m_waitForCompletion;
}
