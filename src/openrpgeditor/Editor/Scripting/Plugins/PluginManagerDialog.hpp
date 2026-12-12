#pragma once

#include "Editor/Dialogs/IDialogController.hpp"
#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"
#include "Utils/SignalSlot.hpp"

#include <map>
#include <string>

/**
 * The Plugin Manager: every plugin the editor found, in load order, with whether it's enabled and how loading it went,
 * and for the selected plugin its details: what's wrong if it didn't load, its metadata, what it depends on and what
 * uses it, and its files. A user plugin's name, author, email, license, version and description can be edited; OK
 * and Apply write them to its meta.json.
 *
 * In plugin developer mode it also shows what each plugin is built against and can export a binary-only copy.
 *
 * It's dockable, and stays open while docked.
 */
class PluginManagerDialog final : public ITypedDialogController<PluginManagerDialog> {
public:
  explicit PluginManagerDialog(EditorPluginManager& manager);

  std::tuple<bool, bool> draw() override;

  // Show in Log, with the plugin's identifier
  rpgmutils::signal<void(const std::string&)> showInLog;
  // Open in Debugger, with the plugin's main script, in plugin developer mode
  rpgmutils::signal<void(const ScriptLocation&)> openInDebugger;

private:
  using Plugin = EditorPluginManager::Plugin;

  // A plugin's metadata as it's being edited
  struct Edit {
    PluginInfo info;
    std::string version;
  };

  void drawList();
  void drawDetails(const Plugin& plugin);
  void drawStatus(const Plugin& plugin);
  void drawInformation(const Plugin& plugin);
  void drawDependencies(const Plugin& plugin);
  void drawProvides(const Plugin& plugin);
  void drawFiles(const Plugin& plugin);
  void drawDeveloper(const Plugin& plugin);
  // Writes the edits that are valid, keeping the rest; false if any couldn't be written
  bool save();
  [[nodiscard]] bool hasValidEdits() const;

  EditorPluginManager& m_manager;
  std::string m_selected;
  std::map<std::string, Edit> m_edits;
  std::string m_saveError;
  bool m_exportDebugInfo{false};
  bool m_exportCompressed{true};
  std::string m_lastExport;
};
