#pragma once
#include "Database/EventCommands/Script.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Widgets/TextEditor.hpp"

struct Dialog_Script : EventCommandDialog<ScriptCommand> {
  Dialog_Script() = delete;
  explicit Dialog_Script(const std::string& name, const std::shared_ptr<ScriptCommand>& cmd = nullptr)
  // Resizable, for longer scripts
  : EventCommandDialog(name, cmd, "Script", 110, 18, ImGuiWindowFlags_NoScrollbar) {
    std::string text = m_command->script;
    for (const auto& next : m_command->moreScript) {
      text += !text.empty() ? "\n" + next->script : next->script;
    }
    if (!text.empty()) {
      m_textEditor.SetText(text);
    }
    m_textEditor.SetupJavascript();
  }

protected:
  void drawPickers() override { TextEditor::DrawPickers(); }
  void drawContents() override;
  void save() override;

private:
  TextEditor m_textEditor;
};
