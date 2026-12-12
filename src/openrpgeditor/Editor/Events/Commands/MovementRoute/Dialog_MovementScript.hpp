#pragma once
#include "Database/EventCommands/MovementRoute/Script.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Widgets/TextEditor.hpp"

struct Dialog_MovementScript : EventCommandDialog<MovementScriptCommand> {
  Dialog_MovementScript() = delete;
  explicit Dialog_MovementScript(const std::string& name, const std::shared_ptr<MovementScriptCommand>& cmd = nullptr)
  // Resizable, for longer lines
  : EventCommandDialog(name, cmd, "MovementScript", 110, 8, ImGuiWindowFlags_NoScrollbar) {
    if (!m_command->script.empty()) {
      m_textEditor.SetText(m_command->script);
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
