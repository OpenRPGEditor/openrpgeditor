#include "Editor/EventCommands/Dialog_TintPicture.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_TintPicture::drawContents() {
  GroupBox pictureGroupBox(trNOOP("Picture"), "##tint_picture_picture_group", {-1, 0});
  if (pictureGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##tint_picture_picture_id", &m_picture, 1, 100)) {
      m_picture = std::clamp(m_picture, 1, 999);
    }
  }
  pictureGroupBox.end();
  GroupBox colorToneGroupBox(trNOOP("Color Tone"), "##tint_picture_color_tone_group", {-1, 0});
  if (colorToneGroupBox.begin()) {
    m_colorPicker.draw();
  }
  colorToneGroupBox.end();
  GroupBox durationGroupBox(trNOOP("Duration"), "##tint_picture_duration_group", {-1, 0});
  if (durationGroupBox.begin()) {
    {
      ImGui::HBoxLayout pictureDurationLayout("##move_picture_duration_layout", {-1, 0});
      // We need to calculate the spinbox size based on the text size for the following checkbox, this allows us to dynamically accommodate languages
      const auto checkboxLabel = trNOOP("Wait for Completion");
      const auto width = ImGui::GetContentRegionAvail().x - (ImGui::CalcTextSize(checkboxLabel).x + ImGui::GetFrameHeightWithSpacing() + (ImGui::GetStyle().FramePadding.x * 2));
      ImGui::BeginChild("##tint_picture_duration", {0, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize,
                        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NavFlattened);
      {
        ImGui::SetNextItemWidth(width);
        if (ImGui::SpinInt("##tint_picture_duration", &m_duration, 1, 100, trNOOP("%d frames (1/60 sec)"))) {
          m_duration = std::clamp(m_duration, 1, 999);
        }
      }
      ImGui::EndChild();
      ImGui::Checkbox(checkboxLabel, &m_waitForCompletion);
    }
  }
  durationGroupBox.end();
}

void Dialog_TintPicture::save() {
  m_command->color.r = m_colorPicker.r();
  m_command->color.g = m_colorPicker.g();
  m_command->color.b = m_colorPicker.b();
  m_command->color.gray = m_colorPicker.gray();
  m_command->duration = m_duration;
  m_command->waitForCompletion = m_waitForCompletion;
}
