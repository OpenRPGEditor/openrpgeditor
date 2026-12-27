#pragma once
#include "Editor/App/Translation.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include "glacier/widgets/bars/ToolBar.hpp"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Editor/App/ToolWindow.hpp"
#include "Editor/Map/PluginBrush.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Scripting/Plugins/EditorBindings.hpp"
#include "Editor/Scripting/Plugins/PluginEditor.hpp"
#include "Editor/Scripting/Plugins/PluginManager.hpp"
#include "glacier/widgets/windows/DesignerWindow.hpp"

namespace editor {
class DatabaseEditor;

class EditorTools {
public:
  EditorTools(glacier::dock::WindowManager& windows, MapState& map, glacier::MenuBar& menu, glacier::StatusBar& status);
  bool load(const std::filesystem::path& script, const std::filesystem::path& layout, bool edit);
  void updatePluginActions(DatabaseEditor& database, glacier::ToolBar& drawing, glacier::ToolBar& plugins, glacier::ActionGroup& brushes, glacier::Action& pencil, glacier::Menu& draw,
                           PluginBrush& brush, const std::function<void()>& showMap);
  [[nodiscard]] std::vector<std::pair<std::string, std::string>> fileExtensions() const;
  void projectOpened();
  void projectClosed();
  bool openDebuggers();
  bool openDesigner(const std::filesystem::path& layout = {}, bool newDocument = false);

  [[nodiscard]] glacier::DesignerWindow* designer() const {
    return m_designer.get();
  }

  void updateDesigner(glacier::render::Renderer& renderer, const glacier::Theme& theme);

  void setProjectAvailable(bool available) {
    m_tileDebug.setEnabled(available && m_tileInfo);
  }

  bool openPluginEditor();
  bool openPluginManager();

  void startInstalledPlugins(const std::filesystem::path& explicitPlugin) {
    m_manager.startInstalled(explicitPlugin);
  }

  [[nodiscard]] ore::script::CommandEditors commandEditors();

  glacier::Action& pluginManagerAction() noexcept {
    return m_openManager;
  }

  glacier::Action& pluginDebuggerAction() noexcept {
    return m_pluginDebug;
  }

  glacier::Menu* debugMenu() const {
    return m_debugMenu;
  }

  void update(glacier::render::Renderer& renderer, const glacier::Theme& theme, int cell);

private:
  friend struct ore::script::EditorBindings;
  void showPlugin(bool edit);
  void bindEditor(ore::script::Bindings& api);
  void updateTileInfo(int cell);

  std::string mapName() const {
    return m_map.entry.name;
  }

  int width() const {
    return m_map.document.width;
  }

  int height() const {
    return m_map.document.height;
  }

  struct PluginActions {
    size_t revision{};
    std::vector<std::unique_ptr<glacier::Action>> tools;
    std::vector<std::unique_ptr<glacier::Action>> commands;
  };

  struct ManagedPlugin {
    ore::script::PluginUi runtime;
    PluginActions actions;
    std::unique_ptr<ToolWindow> panel;
  };

  std::map<std::filesystem::path, ManagedPlugin> m_managed;
  std::vector<std::filesystem::path> m_pendingStops;
  PluginActions m_scriptActions;
  PluginActions m_previewActions;
  bool m_projectOpen{};
  MapState& m_map;
  glacier::StatusBar& m_status;
  ToolWindow m_designerWindow;
  std::unique_ptr<glacier::DesignerWindow> m_designer;
  ToolWindow m_panel;
  ToolWindow m_tileWindow;
  ToolWindow m_pluginWindow;
  ToolWindow m_development;
  ToolWindow m_managerWindow;
  PluginEditor m_editor;
  PluginManager m_manager;
  bool m_closeManager{};
  glacier::Action m_openManager{trNoop("Plugin Manager…")};
  glacier::Action m_openEditor{trNoop("Plugin Editor…")};
  glacier::Menu* m_debugMenu{};
  ore::script::PluginUi m_plugin;
  glacier::JsonLayout m_tileForm;
  glacier::JsonLayout m_diagnosticsForm;
  glacier::TableView* m_tileInfo{};
  glacier::TableView* m_messages{};
  glacier::Action m_preview{trNoop("Plugin Panel")};
  glacier::Action m_edit{trNoop("Edit Plugin Layout")};
  glacier::Action m_save{trNoop("Save Plugin Layout")};
  glacier::Action m_tileDebug{trNoop("Tile Debug")};
  glacier::Action m_pluginDebug{trNoop("Plugin Diagnostics")};
  std::filesystem::path m_layout;
  std::string m_savedLayout;
  int m_cell{};

  // Detached command dialogs may outlive the tools object during shutdown.
  struct Lifetime {};

  std::shared_ptr<Lifetime> m_lifetime = std::make_shared<Lifetime>();
};
} // namespace editor
