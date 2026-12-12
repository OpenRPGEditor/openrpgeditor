#pragma once
#include "Database/EventCommands/Plugin.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangePluginCommand : EventCommandDialog<PluginCommandMV> {
  Dialog_ChangePluginCommand() = delete;
  explicit Dialog_ChangePluginCommand(const std::string& name, const std::shared_ptr<PluginCommandMV>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangePlugin", 29, 4) {
    m_pluginText = m_command->command;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  std::string m_pluginText;
};