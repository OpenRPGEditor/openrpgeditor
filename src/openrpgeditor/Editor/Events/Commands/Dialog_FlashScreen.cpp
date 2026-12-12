#include "Editor/Events/Commands/Dialog_FlashScreen.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>
void Dialog_FlashScreen::drawContents() {
  GroupBox colorToneGroupBox(trNOOP("Flash Color"), "##flash_screen_color_color_group", {-1, 0});
  if (colorToneGroupBox.begin()) {
    m_colorPicker.draw();
  }
  colorToneGroupBox.end();
  m_durationGroup.draw();
}

void Dialog_FlashScreen::save() {
  m_command->color.r = m_colorPicker.r();
  m_command->color.g = m_colorPicker.g();
  m_command->color.b = m_colorPicker.b();
  m_command->color.intensity = m_colorPicker.intensity();
  m_command->duration = m_durationGroup.duration();
  m_command->waitForCompletion = m_durationGroup.waitForCompletion();
}
