#pragma once
#include "Database/EventCommands/MovementRoute/Script.hpp"
#include "Editor/Widgets/TextEditor.hpp"
#include "Editor/Events/Commands/IEventDialogController.hpp"

struct MainWindow;
struct Dialog_MovementScript : IEventDialogController {
  Dialog_MovementScript() = delete;
  explicit Dialog_MovementScript(const std::string& name, const std::shared_ptr<MovementScriptCommand>& cmd = nullptr)
  : IEventDialogController(name)
  , command(cmd) {
    if (command == nullptr) {
      command.reset(new MovementScriptCommand());
    }
    m_Text = command->script;
    if (!m_Text.empty()) {
      m_textEditor.SetText(m_Text);
    }
    m_textEditor.SetupJavascript();
  }
  std::tuple<bool, bool> draw() override;

  std::shared_ptr<IEventCommand> getCommand() override { return command; };

private:
  TextEditor m_textEditor;
  std::string m_Text;
  bool m_confirmed{false};
  std::shared_ptr<MovementScriptCommand> command;
  std::tuple<bool, bool> result;
};