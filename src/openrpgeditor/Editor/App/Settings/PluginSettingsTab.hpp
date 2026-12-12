#pragma once

#include "Editor/App/Settings/ISettingsTab.hpp"

/**
 * Settings for plugins: plugin developer mode, which shows the tools for writing plugins, and how long a plugin can
 * run before it's stopped.
 */
class PluginSettingsTab final : public ISettingsTab {
public:
  void draw() override;
  std::string title() const override { return tr("Plugins"); }
  constexpr std::string_view id() const override { return "settings_tab_plugins"; }
};
