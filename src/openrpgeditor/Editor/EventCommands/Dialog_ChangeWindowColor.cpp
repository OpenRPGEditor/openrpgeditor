#include "Editor/EventCommands/Dialog_ChangeWindowColor.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeWindowColor::drawContents() { m_colorPicker.draw({ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x, (ImGui::GetContentRegionAvail().y * .8f)}); }

void Dialog_ChangeWindowColor::save() {
  m_command->r = m_colorPicker.r();
  m_command->g = m_colorPicker.g();
  m_command->b = m_colorPicker.b();
}
