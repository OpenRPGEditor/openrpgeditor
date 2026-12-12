#pragma once

#include "Editor/App/DirectoryMonitor.hpp"
#include "Editor/Scripting/Plugins/PluginExtensions.hpp"
#include "Editor/Scripting/Plugins/PluginHost.hpp"
#include "Editor/Scripting/Plugins/PluginInfo.hpp"
#include "Editor/Scripting/Plugins/PluginLog.hpp"
#include "Editor/Scripting/Plugins/PluginResolver.hpp"
#include "Editor/Scripting/Plugins/ScriptDebugger.hpp"

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

/**
 * The plugin manager. Plugins are folders, each with a meta.json and its scripts under src/: the editor's own, such as
 * ore.core, in its resources' plugins folder, and the user's in plugins/ in the editor's config folder, which is
 * watched, so a plugin is reloaded when its files change.
 *
 * Loading goes:
 *
 *  1. Every folder's meta.json is read. One that can't be read, or that repeats another's identifier, is reported.
 *  2. The resolver works out what can load, what each plugin links against, and in what order (PluginResolver).
 *  3. Each plugin is built in that order, after what it links against. Before its own scripts it's given the
 *     declarations of what it links: each library's shared classes, interfaces, enums and functions, and its [export]
 *     functions, imported from the library's module. It's also given preprocessor words: ORE_EDITOR, and for each
 *     plugin it links HAS_<ID> and <ID>_VERSION, e.g. HAS_ORE_MONSTERKIT and ORE_MONSTERKIT_VERSION 10200 for 1.2.0.
 *     A plugin with "compiled": true in its meta.json is loaded from its bytecode, bin/<main-script>.plug, when that
 *     was built against what it links now, and is built from source otherwise. Bytecode is saved after building when
 *     "compiled" is true, and for every plugin in plugin developer mode. bin/<main-script>.plug.json says what the
 *     bytecode was built against (AngelScript's version, its link declarations and words, and a hash of each source
 *     file) and what it exports, as [export] isn't kept in bytecode.
 *     A plugin can ship as bytecode only: meta.json with "compiled": true and bin/, without src/. It can't be
 *     rebuilt, so it's loaded as it is, and loading checks what it links: if a library it links is missing, or lacks
 *     something it uses, loading fails and says what it was built against.
 *  4. A plugin of type "plugin" then has its class that extends EditorPlugin created, and its onLoad called. A
 *     library is only built: other plugins use it.
 *
 * Unloading runs the other way: onUnload, then the modules go, dependents before what they depend on. Changing what's
 * enabled, or a plugin's files, unloads everything and loads it again between frames, as the links between plugins
 * are fixed when they're built.
 */
class EditorPluginManager {
public:
  static constexpr auto DeveloperModeSetting = "pluginDeveloperMode";
  static constexpr auto TimeLimitSetting = "pluginTimeLimit";

  struct Plugin {
    std::filesystem::path directory;
    PluginInfo info;
    // One of the editor's own plugins, from its resources: always enabled, and never written to
    bool builtIn{false};
    // Why meta.json couldn't be used, if it couldn't
    std::string manifestError;
    bool enabled{true};

    PluginStatus status{PluginStatus::Disabled};
    std::string detail;
    std::vector<PluginLink> links;
    std::vector<std::string> notes;

    asIScriptModule* module{nullptr};
    std::vector<std::string> sections;
    std::vector<asIScriptFunction*> exports;
    std::string linkDeclarations;
    // Whether it was loaded from its compiled copy in bin/
    bool fromBytecode{false};
    // No src/: only its compiled copy, which can't be rebuilt
    bool binaryOnly{false};
    // For a plugin loaded from bytecode: what it was built against, e.g. "ore.monsterkit 1.2.0"
    std::string builtAgainst;
    // What happened with its compiled copy
    std::string bytecodeNote;
    ScriptObject instance;
    int loadIndex{-1};
  };

  static EditorPluginManager& instance();

  /**
   * Registers the plugin API with the script engine and loads the plugins. Called once the engine is initialized.
   */
  bool initialize();
  /**
   * Unloads every plugin and lets go of the engine's contexts. Called before the engine shuts down.
   */
  void shutdownAllPlugins();
  /**
   * Called each frame, just after ImGui::NewFrame(), so plugins' onLoad and onUnload can use ImGui: reloads if a
   * plugin's files changed or something asked to, before anything else in the frame runs a script.
   */
  void update();
  void requestReload() { m_reloadRequested = true; }
  void reload();

  // Calls each plugin's onDraw
  void callDraws();

  [[nodiscard]] const std::vector<Plugin>& plugins() const { return m_plugins; }
  [[nodiscard]] const Plugin* plugin(const std::string& identifier) const;
  [[nodiscard]] bool pluginLoaded(const std::string& identifier) const;
  [[nodiscard]] const std::vector<std::string>& loadOrder() const { return m_loadOrder; }
  void setEnabled(const std::string& identifier, bool enabled);

  [[nodiscard]] PluginLog& log() { return m_log; }
  [[nodiscard]] PluginHost* host() const { return m_host.get(); }
  // The tabs plugins added to the database editor
  [[nodiscard]] std::vector<IDBEditorTab*> databaseTabs() const { return m_extensions ? m_extensions->databaseTabs() : std::vector<IDBEditorTab*>{}; }

  // The editor a plugin added for a game plugin's MZ command, or none
  [[nodiscard]] const ScriptPluginCommandEditor* pluginCommandEditor(const std::string& pluginName, const std::string& commandName) const {
    return m_extensions ? m_extensions->pluginCommandEditor(pluginName, commandName) : nullptr;
  }

  /**
   * A project was opened, once its database is ready, or is about to be closed: each loaded plugin's
   * onProjectOpened() or onProjectClosed() is called. A plugin loaded while a project is open has its
   * onProjectOpened() called after its onLoad().
   */
  void projectOpened();
  void projectClosed();

  // The script debugger, which only pauses in plugin developer mode
  [[nodiscard]] ScriptDebugger* debugger() const { return m_debugger.get(); }
  [[nodiscard]] const std::filesystem::path& pluginsDirectory() const { return m_directory; }
  [[nodiscard]] const std::filesystem::path& builtInPluginsDirectory() const { return m_builtInDirectory; }

  /**
   * Plugin developer mode, from the Settings dialog: the tools for writing plugins. Also saves every plugin's
   * bytecode when it's built, so it can be shipped compiled; off, bytecode is only saved for plugins with
   * "compiled": true.
   */
  [[nodiscard]] static bool developerMode();

  /**
   * Writes a copy of a plugin loaded from source that ships as bytecode only, beside the plugins folder in
   * exported/: its meta.json, with "compiled" set, and bin/, without src/. Returns the folder, or an empty path if it
   * couldn't.
   */
  std::filesystem::path exportBinaryOnly(const std::string& identifier, bool keepDebugInfo, bool compress);

  /**
   * Writes a plugin's edited name, author, email, license, version and description to its meta.json, updating
   * last-modified and keeping the rest of the file as it is. The plugins are reloaded with it. Returns why it couldn't,
   * or nothing.
   */
  std::string saveMetadata(const std::string& identifier, const PluginInfo& edited);

private:
  EditorPluginManager();
  ~EditorPluginManager();
  EditorPluginManager(const EditorPluginManager&) = delete;
  EditorPluginManager& operator=(const EditorPluginManager&) = delete;

  void discover();
  void discoverIn(const std::filesystem::path& directory, bool builtIn, std::map<std::string, std::filesystem::path>& identifiers);
  void unloadAll();
  void load(Plugin& plugin);
  bool buildModule(Plugin& plugin, const std::vector<std::pair<std::string, std::string>>& words);
  void fail(Plugin& plugin, PluginStatus status, std::string detail);
  [[nodiscard]] std::string linkDeclarations(const Plugin& plugin) const;
  // The versions of what a plugin links against, by identifier
  [[nodiscard]] std::map<std::string, std::string> linkedVersions(const Plugin& plugin) const;
  [[nodiscard]] Plugin* find(const std::string& identifier);
  // Notes a file the manager wrote, so the folder watcher doesn't reload for it
  void wrote(const std::filesystem::path& file);
  void onPluginsChanged(const std::filesystem::path& path);
  // Gives the debugger the files of the loaded plugins, and of those that didn't compile
  void updateDebugSources();
  bool registerBindings();

  PluginLog m_log;
  std::unique_ptr<PluginHost> m_host;
  std::unique_ptr<ScriptDebugger> m_debugger;
  std::unique_ptr<PluginExtensions> m_extensions;
  bool m_projectOpen{false};
  DirectoryMonitor m_directoryMonitor;
  std::filesystem::path m_directory;
  std::filesystem::path m_builtInDirectory;
  std::vector<Plugin> m_plugins;
  std::vector<std::string> m_loadOrder;
  // The folder watcher runs on a thread of its own: it only asks for a reload, which happens between frames
  std::atomic_bool m_reloadRequested{false};
  // Files the manager wrote, and when, which the folder watcher reports too
  std::mutex m_writtenMutex;
  std::map<std::filesystem::path, std::filesystem::file_time_type> m_written;
  bool m_initialized{false};
};
