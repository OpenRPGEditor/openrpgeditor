#include "Editor/Events/Commands/MovementRoute/Dialog_MovementScript.hpp"

#include "Database/Globals.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>

namespace {
// What's below the editor: the separator and the row of buttons
float buttonBoxHeight() { return ImGui::GetFrameHeightWithSpacing() + ImGui::GetDPIScaledValue(1.5f) + ImGui::GetStyle().ItemSpacing.y; }
} // namespace

void Dialog_MovementScript::drawContents() { m_textEditor.DrawPanel("TextEditor", false, true, buttonBoxHeight()); }

void Dialog_MovementScript::save() {
  // A route's script is one line, as the game runs it
  const std::vector<std::string> scripts = splitString(m_textEditor.GetText(), '\n');
  m_command->script = scripts.empty() ? std::string{} : scripts.front();
}
