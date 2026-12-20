#pragma once

#include "Editor/App/ToolWindow.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Scripting/Plugins/EditorBindings.hpp"
#include "Editor/Scripting/Plugins/PluginEditor.hpp"
#include "Editor/Scripting/Plugins/PluginManager.hpp"

namespace editor {
class EditorTools {
public:
  EditorTools(glacier::dock::WindowManager& windows, MapState& map, glacier::MenuBar& menu, glacier::StatusBar& status);
  bool load(const std::filesystem::path& script, const std::filesystem::path& layout, bool edit);
  bool openDebuggers();
  bool openPluginEditor();
  bool openPluginManager();
  bool openCommandEditor(const nlohmann::ordered_json& command, ore::script::PluginUi& target) {
    return m_editor.preview().openCommandEditor(command, target) || m_plugin.openCommandEditor(command, target);
  }
  glacier::Menu* debugMenu() const { return m_debugMenu; }
  void update(glacier::render::Renderer& renderer, const glacier::Theme& theme, int cell);

private:
  friend struct ore::script::EditorBindings;
  void showPlugin(bool edit);
  void bindEditor(ore::script::Bindings& api);
  void updateTileInfo(int cell);
  std::string mapName() const { return m_map.entry.name; }
  int width() const { return m_map.document.width; }
  int height() const { return m_map.document.height; }

  MapState& m_map;
  glacier::StatusBar& m_status;
  ToolWindow m_panel, m_tileWindow, m_pluginWindow, m_development, m_managerWindow;
  PluginEditor m_editor;
  PluginManager m_manager;
  bool m_closeManager{};
  glacier::Action m_openManager{glacier::tr("Plugin Manager…")};
  glacier::Action m_openEditor{"Plugin Editor…"};
  glacier::Menu* m_debugMenu{};
  ore::script::PluginUi m_plugin;
  glacier::JsonLayout m_tileForm, m_diagnosticsForm;
  glacier::TableView* m_tileInfo{};
  glacier::TableView* m_messages{};
  glacier::Action m_preview{"Plugin Panel"}, m_edit{"Edit Plugin Layout"}, m_save{"Save Plugin Layout"}, m_tileDebug{"Tile Debug"}, m_pluginDebug{"Plugin Diagnostics"};
  std::filesystem::path m_layout;
  int m_cell{};
};
} // namespace editor
