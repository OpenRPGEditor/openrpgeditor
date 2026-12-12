#include "Editor/Events/Commands/Dialog_ChangePluginCommand.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <tuple>

void Dialog_ChangePluginCommand::drawContents() {
  ImGui::SetNextItemWidth(-1);
  ImGui::InputText("##plugin_input", &m_pluginText);
}

void Dialog_ChangePluginCommand::save() { m_command->command = m_pluginText; }
