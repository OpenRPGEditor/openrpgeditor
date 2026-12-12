#pragma once

#include "Editor/Dialogs/IDialogController.hpp"
#include "Editor/Scripting/Plugins/PluginLog.hpp"
#include "Utils/SignalSlot.hpp"

#include <array>
#include <string>

/**
 * The Plugin Log: what plugins, the compiler and the plugin manager report, as the plugin manager's log keeps it.
 * Entries can be filtered by level, source, plugin and text, and runtime errors open to their call stack.
 *
 * It's dockable, and stays open while docked.
 */
class PluginLogDialog final : public ITypedDialogController<PluginLogDialog> {
public:
  explicit PluginLogDialog(PluginLog& log);

  std::tuple<bool, bool> draw() override;

  // Shows only what one plugin logged, as the Plugin Manager's Show in Log does, and opens the log
  void showPlugin(const std::string& plugin);

  /**
   * A location was clicked, in an entry or its call stack. Locations are only links while something's connected,
   * as the debugger is in plugin developer mode.
   */
  rpgmutils::signal<void(const ScriptLocation&)> locationClicked;
  void setLocationsClickable(const bool clickable) { m_locationsClickable = clickable; }

private:
  void drawFilters();
  void drawEntries();
  void drawLocation(const ScriptLocation& location);
  [[nodiscard]] bool shown(const PluginLog::Entry& entry) const;

  PluginLog& m_log;
  std::array<bool, 3> m_showLevel{true, true, true};
  std::array<bool, 4> m_showSource{true, true, true, true};
  std::string m_pluginFilter;
  std::string m_textFilter;
  bool m_follow{true};
  bool m_locationsClickable{false};
  // The log's revision when it was last drawn, to follow what's new
  std::size_t m_shownRevision{0};
};
