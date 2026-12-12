#include "Editor/Events/Commands/Dialog_TintScreen.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_TintScreen::drawContents() {
  GroupBox colorToneGroupBox(trNOOP("Color Tone"), "##tint_picture_color_tone_group", {-1, 0});
  if (colorToneGroupBox.begin()) {
    m_colorPicker.draw();
  }
  colorToneGroupBox.end();
  m_durationGroup.draw();
}

void Dialog_TintScreen::save() {
  m_command->color.r = m_colorPicker.r();
  m_command->color.g = m_colorPicker.g();
  m_command->color.b = m_colorPicker.b();
  m_command->color.gray = m_colorPicker.gray();
  m_command->duration = m_durationGroup.duration();
  m_command->waitForCompletion = m_durationGroup.waitForCompletion();
}
