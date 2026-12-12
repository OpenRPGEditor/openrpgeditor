#include "Editor/Events/Commands/Dialog_TintPicture.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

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
  m_durationGroup.draw();
}

void Dialog_TintPicture::save() {
  m_command->color.r = m_colorPicker.r();
  m_command->color.g = m_colorPicker.g();
  m_command->color.b = m_colorPicker.b();
  m_command->color.gray = m_colorPicker.gray();
  m_command->duration = m_durationGroup.duration();
  m_command->waitForCompletion = m_durationGroup.waitForCompletion();
}
