#include "Editor/Events/Commands/Dialog_Comment.hpp"

#include "Database/Globals.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

void Dialog_Comment::drawContents() {
  ImGui::InputTextMultiline("##comment", &m_comment, {-1, ImGui::GetTextLineHeight() * MaxLines + ImGui::GetStyle().FramePadding.y * 2}, ImGuiInputTextFlags_AllowTabInput);
}

void Dialog_Comment::save() {
  std::vector<std::string> lines = splitString(m_comment, '\n');
  if (lines.size() > MaxLines) {
    lines.resize(MaxLines);
  }
  m_command->text = lines.empty() ? std::string{} : lines.front();
  m_command->nextComments.clear();
  for (size_t i = 1; i < lines.size(); ++i) {
    m_command->nextComments.emplace_back(std::make_shared<NextCommentCommand>())->text = lines[i];
  }
}
