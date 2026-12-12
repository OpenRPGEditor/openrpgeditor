#include "Editor/Events/Commands/Dialog_Script.hpp"

#include "Database/Globals.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>

namespace {
// What's below the editor: the separator and the row of buttons
float buttonBoxHeight() { return ImGui::GetFrameHeightWithSpacing() + ImGui::GetDPIScaledValue(1.5f) + ImGui::GetStyle().ItemSpacing.y; }
} // namespace

void Dialog_Script::drawContents() { m_textEditor.DrawPanel("TextEditor", false, true, buttonBoxHeight()); }

void Dialog_Script::save() {
  const std::vector<std::string> scripts = splitString(m_textEditor.GetText(), '\n');
  // The first line is the command's, the rest replace its continuation lines, if it still has any
  m_command->script = scripts.empty() ? std::string{} : scripts.front();
  m_command->moreScript.clear();
  for (size_t i = 1; i < scripts.size(); ++i) {
    m_command->moreScript.emplace_back(std::make_shared<NextScriptCommand>())->script = scripts[i];
    m_command->moreScript.back()->setIndent(m_command->indent().value());
  }
}
