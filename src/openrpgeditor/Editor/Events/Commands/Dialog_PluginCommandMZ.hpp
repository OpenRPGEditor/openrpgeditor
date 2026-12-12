#pragma once

#include "Database/EventCommands/Plugin.hpp"
#include "Database/PluginHeader.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

#include <map>
#include <optional>
#include <string>

/**
 * MZ's Plugin Command: a game plugin, one of the commands its header declares, and the command's arguments.
 *
 * The arguments are a form made from the header's @arg tags, with a field for each type: text, numbers in their
 * range, on and off, a choice of options, a database entry by ID, and lists and structs as JSON. If an editor plugin
 * added an editor for the command, with editor.addPluginCommand(), that's drawn instead, and writes the lines shown
 * under the command in the command list.
 */
struct Dialog_PluginCommandMZ : EventCommandDialog<PluginCommandMZ> {
  Dialog_PluginCommandMZ() = delete;
  explicit Dialog_PluginCommandMZ(const std::string& name, const std::shared_ptr<PluginCommandMZ>& cmd = nullptr);

protected:
  void drawContents() override;
  void save() override;

private:
  // The header of a plugin in js/plugins, read the first time it's asked for
  const PluginHeader* header(const std::string& plugin);
  // The arguments a command starts with: each one's @default
  void resetArguments(const PluginHeaderCommand* command);
  void drawArgument(const PluginHeaderParameter& argument);
  [[nodiscard]] std::vector<std::string> lines(const PluginHeaderCommand* command);

  // What's being edited, so Cancel leaves the command as it was
  PluginCommandMZ m_edit;
  std::map<std::string, std::optional<PluginHeader>> m_headers;
};
