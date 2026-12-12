#pragma once

#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Scripting/Plugins/PluginHost.hpp"
#include "Editor/Widgets/GroupBox.hpp"

#include <imgui_internal.h>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct PluginCommandMZ;
class ScriptMapTool;

/**
 * A database editor tab written in AngelScript: a script object that implements IScriptableDatabaseTab, standing in
 * for a C++ tab. The database editor lists, draws, applies and cancels it as it does its own tabs.
 */
class ScriptDatabaseTab final : public IDBEditorTab {
public:
  ScriptDatabaseTab(PluginHost& host, ScriptObject object, const std::string& plugin);

  void draw() override;
  void onApplied() override;
  void onCancelled() override;
  [[nodiscard]] bool isReady() const override { return true; }
  void initialize() override {}
  [[nodiscard]] bool isInitialized() const override { return true; }
  [[nodiscard]] std::string tabName() const override { return m_title; }
  [[nodiscard]] std::string_view tabId() const override { return m_id; }

private:
  PluginHost& m_host;
  ScriptObject m_object;
  // Asked once, when it's added: the list of tabs is drawn every frame
  std::string m_title;
  std::string m_id;
};

/**
 * The editor for an MZ plugin command written in AngelScript: a script object that implements IScriptablePluginCommand.
 * It draws the arguments in the Plugin Command dialog in place of the form the game plugin's header gives, and writes
 * the lines shown under the command in the event's command list.
 */
class ScriptPluginCommandEditor {
public:
  ScriptPluginCommandEditor(PluginHost& host, ScriptObject object)
  : m_host(host)
  , m_object(std::move(object)) {}

  // The lines shown under the command, one per line of the text
  [[nodiscard]] std::string summary(PluginCommandMZ& command) const;
  void edit(PluginCommandMZ& command) const;

private:
  PluginHost& m_host;
  ScriptObject m_object;
};

/**
 * A toolbar action a plugin added: the functions it gave, which are released when the plugin is unloaded.
 */
class ScriptToolbarAction {
public:
  ScriptToolbarAction(PluginHost& host, asIScriptFunction* triggered, asIScriptFunction* checked, asIScriptFunction* enabled)
  : m_host(host)
  , m_triggered(triggered)
  , m_checked(checked)
  , m_enabled(enabled) {}
  ~ScriptToolbarAction();
  ScriptToolbarAction(const ScriptToolbarAction&) = delete;
  ScriptToolbarAction& operator=(const ScriptToolbarAction&) = delete;

  void trigger() const { m_host.callFunction(m_triggered); }
  [[nodiscard]] bool hasChecked() const { return m_checked; }
  [[nodiscard]] bool hasEnabled() const { return m_enabled; }
  [[nodiscard]] bool checked() const { return m_host.callCondition(m_checked, false); }
  [[nodiscard]] bool enabled() const { return m_host.callCondition(m_enabled, true); }

private:
  PluginHost& m_host;
  asIScriptFunction* m_triggered;
  asIScriptFunction* m_checked;
  asIScriptFunction* m_enabled;
};

/**
 * What plugins add to the editor, each kept with the plugin that added it, so it goes when that plugin does. It's the
 * "editor" object in scripts, and keeps the state of the ui:: widgets a script has begun.
 */
class PluginExtensions {
public:
  explicit PluginExtensions(PluginHost& host);
  ~PluginExtensions();
  PluginExtensions(const PluginExtensions&) = delete;
  PluginExtensions& operator=(const PluginExtensions&) = delete;

  /**
   * Registers the editor's API with the engine, bound to this object and to the plugin log, not to globals:
   *
   *   - ui::, the editor's widgets: labels, fields, lists and group boxes. A field takes the value to show and returns
   *     the value after any edit, as in "name = ui::textField("Name", name);", as scripts can't hold references to the
   *     editor's values. ui::edited() says whether the last field changed.
   *   - IScriptableDatabaseTab, the interface a plugin's database tab implements
   *   - editor.addDatabaseTab(), which adds one to the database editor
   *   - editor.addToolbarAction(), which adds an action that can go on any toolbar. It starts on the Plugins toolbar,
   *     unless the user changed that toolbar's buttons; the toolbar editor puts it anywhere else.
   *   - PluginCommand, an MZ plugin command's arguments, and IScriptablePluginCommand, the interface the editor for one
   *     implements, which editor.addPluginCommand() adds for a game plugin's command
   *   - MapStroke, MapCell and IScriptableMapTool, the interface a drawing tool implements, which editor.addMapTool()
   *     adds to the Drawing Tools toolbar and the Draw menu; see ScriptMapTool
   */
  bool registerBindings(asIScriptEngine* engine);

  [[nodiscard]] std::vector<IDBEditorTab*> databaseTabs() const;
  // The editor a plugin added for a game plugin's command, or none
  [[nodiscard]] const ScriptPluginCommandEditor* pluginCommandEditor(const std::string& pluginName, const std::string& commandName) const;

  // Removes what a plugin added, after its onUnload
  void removeExtensionsOf(const std::string& plugin);

  // Called from scripts
  void addDatabaseTab(asIScriptObject* tab);
  void addPluginCommand(const std::string& pluginName, const std::string& commandName, asIScriptObject* editor);
  void addMapTool(const std::string& id, asIScriptObject* tool);
  void addToolbarAction(const std::string& id, const std::string& icon, const std::string& title, const std::string& toolTip, asIScriptFunction* triggered, asIScriptFunction* checked,
                        asIScriptFunction* enabled);
  bool beginGroupBox(const std::string& title);
  void endGroupBox();

private:
  /**
   * Ends the group boxes a failed drawing call left open, innermost first, each from ImGui's state just inside it, so
   * its draw list channels are merged before ImGui recovers the rest. After a call that didn't fail, ends any it left
   * open and logs it.
   */
  void recoverGroupBoxes();
  // Unregisters a plugin's toolbar actions, or every plugin's
  void removeToolbarActions(const std::string* plugin);
  // Removes a plugin's drawing tools, or every plugin's
  void removeMapTools(const std::string* plugin);
  void afterDrawing(bool ok);

  template <typename T>
  struct Owned {
    std::string plugin;
    std::shared_ptr<T> extension;
  };

  struct OpenGroupBox {
    std::unique_ptr<GroupBox> groupBox;
    ImGuiErrorRecoveryState state;
  };

  PluginHost& m_host;
  std::vector<Owned<ScriptDatabaseTab>> m_databaseTabs;
  std::map<std::pair<std::string, std::string>, Owned<ScriptPluginCommandEditor>> m_pluginCommands;
  // The IDs of the toolbar actions plugins added, by plugin
  std::multimap<std::string, std::string> m_toolbarActions;
  // The drawing tools plugins added, by plugin
  std::multimap<std::string, std::shared_ptr<ScriptMapTool>> m_mapTools;
  std::vector<OpenGroupBox> m_openGroupBoxes;
};
