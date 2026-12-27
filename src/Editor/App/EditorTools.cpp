#include "Editor/App/EditorTools.hpp"
#include "Editor/App/DebugTable.hpp"
#include "Editor/App/DesignerWidgets.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Map/PluginBrush.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include "glacier/widgets/bars/ToolBar.hpp"
#include <functional>

#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#if ORE_COMPILE_LAYOUTS
#include "Editor/App/DebugTiles.ui.hpp"
#include "Editor/App/PluginDiagnostics.ui.hpp"
#endif

#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
// Table layouts use one tab-separated header row. Data and input remain
// with the native table so scrolling and selection follow the tool window.
glacier::WidgetFactory::Control createTable(glacier::Widget& parent, const glacier::WidgetFactory::Properties& props) {
  std::istringstream row(props.text);
  std::vector<std::string> headers;
  for (std::string header; std::getline(row, header, '\t');) {
    headers.push_back(glacier::tr(header));
  }

  auto* table = parent.emplaceChild<glacier::TableView>();
  table->setHeaders(std::move(headers));
  return glacier::WidgetFactory::describe(*table);
}

#if ORE_COMPILE_LAYOUTS
using TableSource = const glacier::LayoutDefinition&;
#else
using TableSource = std::string_view;
#endif

glacier::TableView* loadTable(glacier::JsonLayout& form, TableSource source) {
  glacier::DiagnosticBag diagnostics;
  form.factory().overrideCreator("TableView", createTable);
#if ORE_COMPILE_LAYOUTS
  const bool loaded = form.load(source, diagnostics);
#else
  const auto bytes = glacier::Resource::read(source);
  const bool loaded = bytes && form.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  auto* table = loaded ? dynamic_cast<glacier::TableView*>(form.rootWidget()) : nullptr;
  if (!table) {
    diagnostics.error("{}", glacier::tr("The debug layout requires a TableView root"));
  }

  return table;
}

std::string readText(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}
} // namespace

EditorTools::EditorTools(glacier::dock::WindowManager& windows, MapState& map, glacier::MenuBar& menu, glacier::StatusBar& status)
: m_map(map)
, m_status(status)
, m_designerWindow(windows, glacier::tr("Layout Designer"), 1320, 800)
, m_panel(windows, glacier::tr("Plugin UI"), 1080, 660)
, m_tileWindow(windows, glacier::tr("Tile Debug"), 620, 420)
, m_pluginWindow(windows, glacier::tr("Plugin Diagnostics"), 780, 440)
, m_development(windows, glacier::tr("Plugin Editor"), 1220, 760)
, m_managerWindow(windows, glacier::tr("Plugin Manager"), 1080, 720)
, m_editor([this](ore::script::Bindings& api) {
  bindEditor(api);
}) {
  const auto project = [this]() {
    if (m_map.path.empty()) {
      return std::filesystem::path{};
    }

    std::error_code error;
    const auto path = std::filesystem::absolute(m_map.path, error);
    return error ? std::filesystem::path{} : path.parent_path().parent_path();
  };

  const auto configure = [project](ore::script::PluginUi& runtime) {
    runtime.setProjectRootProvider(project);
    runtime.diagnostics() = glacier::DiagnosticBag(glacier::spdlogSink(Log::logger(Log::Source::Plugin)));
    runtime.setLogger([&runtime](std::string_view text) {
      runtime.diagnostics().info("{}", text);
    });
  };

  configure(m_plugin);
  configure(m_editor.preview());
#if ORE_COMPILE_LAYOUTS
  m_tileInfo = loadTable(m_tileForm, glacier::generated::DEBUG_TILES);
  m_messages = loadTable(m_diagnosticsForm, glacier::generated::PLUGIN_DIAGNOSTICS);
#else
  m_tileInfo = loadTable(m_tileForm, ":/assets/layouts/DebugTiles.json");
  m_messages = loadTable(m_diagnosticsForm, ":/assets/layouts/PluginDiagnostics.json");
#endif
#if ORE_LIVE_LAYOUTS
  if (m_tileInfo) {
    LiveLayouts::track(m_tileForm, "DebugTiles");
  }

  if (m_messages) {
    LiveLayouts::track(m_diagnosticsForm, "PluginDiagnostics");
  }
#endif
  m_tileDebug.setEnabled(m_tileInfo != nullptr);
  m_pluginDebug.setEnabled(m_messages != nullptr);
  auto* plugins = menu.addMenu(trNoop("&Plugins"));
  for (auto* item : {&m_openManager, &m_openEditor, &m_preview, &m_edit, &m_save}) {
    plugins->addAction(item);
  }

  auto* debug = m_debugMenu = menu.addMenu(trNoop("De&bug"));
  debug->addAction(&m_tileDebug);
  debug->addAction(&m_pluginDebug);
  m_openManager.triggered.connect([this](bool) {
    openPluginManager();
  });

  m_manager.closeRequested.connect([this] {
    m_closeManager = true;
  });

  m_manager.openRequested.connect([this](const std::filesystem::path& manifest) {
    if (openPluginEditor() && !m_editor.open(manifest)) {
      m_status.showMessage(std::string(m_editor.status()));
    }
  });

  const auto loadPlugin = [this, configure, &windows](const std::filesystem::path& manifest, glacier::DiagnosticBag& diagnostics) {
    auto [it, added] = m_managed.try_emplace(manifest);
    auto& plugin = it->second;
    if (added) {
      configure(plugin.runtime);
    }

    ore::script::PluginUi::ShaderBackend shaders;
    if (m_manager.shadersAllowed(manifest)) {
      shaders = windows.device().backendType();
    }

    if (!m_editor.loadInto(manifest, plugin.runtime, diagnostics, shaders)) {
      if (added) {
        m_managed.erase(it);
      }

      return false;
    }

    std::erase(m_pendingStops, manifest);
    const auto source = plugin.runtime.source();
    if (source.empty() || source == "[]") {
      if (plugin.panel) {
        plugin.panel->close();
      }
    } else {
      if (!plugin.panel) {
        plugin.panel = std::make_unique<ToolWindow>(windows, manifest.parent_path().filename().string(), 1080, 660);
      }

      if (!plugin.panel->open()) {
        diagnostics.warning("{}", glacier::tr("Could not open the plugin panel"));
      }
    }

    return true;
  };

  m_manager.setLoader(loadPlugin, [this](const std::filesystem::path& manifest) {
    if (auto it = m_managed.find(manifest); it != m_managed.end()) {
      if (it->second.panel) {
        it->second.panel->close();
      }

      it->second.runtime.retireCommandEditors();
      m_pendingStops.push_back(manifest);
    }
  });

  m_openEditor.triggered.connect([this](bool) {
    openPluginEditor();
  });

  m_preview.triggered.connect([this](bool) {
    showPlugin(false);
  });

  m_edit.triggered.connect([this](bool) {
    showPlugin(true);
  });

  m_save.triggered.connect([this](bool) {
    if (!m_layout.empty() && m_plugin.isEditing()) {
      const bool saved = m_plugin.editor().save(m_layout);
      if (saved) {
        m_savedLayout = m_plugin.source();
      }

      m_status.showMessage(saved ? glacier::tr("Saved plugin layout") : glacier::tr("Could not save plugin layout"));
    }
  });

  m_tileDebug.triggered.connect([this](bool) {
    m_tileWindow.open();
  });

  m_pluginDebug.triggered.connect([this](bool) {
    m_pluginWindow.open();
  });
}

void EditorTools::showPlugin(bool edit) {
  if (!m_plugin.setEditing(edit)) {
    m_status.showMessage(glacier::tr("Correct the layout errors before switching to preview"));
    return;
  }

  if (edit) {
    m_plugin.editor().setDesignMode(true);
  }

  m_save.setEnabled(edit && !m_layout.empty());
  if (!m_panel.open()) {
    m_status.showMessage(glacier::tr("Could not create the plugin window"));
  }
}

bool EditorTools::openDesigner(const std::filesystem::path& layout, bool newDocument) {
  if (!m_designerWindow.open()) {
    m_status.showMessage(glacier::tr("Could not create the layout designer"));
    return false;
  }

  if (m_designer) {
    if (!newDocument && (layout.empty() || layout == m_designer->file())) {
      return true;
    }

    if (m_designer->modified()) {
      m_status.showMessage(glacier::tr("Save or close the current layout before opening another form"));
      return false;
    }
  } else {
    m_designer = std::make_unique<glacier::DesignerWindow>(*m_designerWindow.window());
    registerDesignerWidgets(m_designer->editor().preview().factory());
    m_designer->saved.connect([this](const std::filesystem::path& file) {
      m_status.showMessage(glacier::trFormat("Saved layout {}", file.filename().string()));
    });
#if ORE_LIVE_LAYOUTS
    m_designer->documentChanging.connect([] {
      LiveLayouts::detach();
    });
#endif
  }

  if (!m_designer->open(layout)) {
    m_status.showMessage(glacier::trFormat("Could not open layout {}", layout.string()));
    return false;
  }

  return true;
}

void EditorTools::updateDesigner(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m_designer) {
    return;
  }

  m_designerWindow.syncScale(renderer);
  if (m_designer->update(renderer, theme)) {
    return;
  }

#if ORE_LIVE_LAYOUTS
  LiveLayouts::detach();
#endif
  m_designer.reset();
  m_designerWindow.close();
}

bool EditorTools::openPluginManager() {
  m_manager.discover(m_map.path.empty() ? std::filesystem::path{} : m_map.path.parent_path().parent_path() / "plugins", ore::script::PluginPaths::user());
  if (m_managerWindow.open()) {
    return true;
  }

  m_status.showMessage(glacier::tr("Could not create the plugin manager"));
  return false;
}

bool EditorTools::openPluginEditor() {
  m_editor.discover(m_map.path.empty() ? std::filesystem::path{} : m_map.path.parent_path().parent_path() / "plugins", ore::script::PluginPaths::user());
  if (m_development.open()) {
    return true;
  }

  m_status.showMessage(glacier::tr("Could not create the plugin editor"));
  return false;
}

void EditorTools::bindEditor(ore::script::Bindings& api) {
  ore::script::EditorBindings::bind(api, *this);
}

bool EditorTools::load(const std::filesystem::path& script, const std::filesystem::path& layout, bool edit) {
  m_layout = layout;
  m_save.setEnabled(false);
  if (!script.empty()) {
    const bool opened = m_editor.open(script, layout);
    if (script.extension() != ".as") {
      return opened && m_editor.run();
    }
  }

  const auto configure = [this](ore::script::Bindings& api) {
    bindEditor(api);
  };

  if (!script.empty() && !m_plugin.loadScript(readText(script), configure, ore::script::PluginUi::directoryForScript(script), script)) {
    return false;
  }

  if (!layout.empty() && !m_plugin.loadLayout(readText(layout))) {
    return false;
  }

  if (layout.empty() && script.empty()) {
    if (!m_plugin.loadScript(R"(
      void buildUi() {
        ui::load("""[{"type":"Label","id":"title","text":"Active map","translatable":true},
                     {"type":"Label","id":"name"},
                     {"type":"PushButton","id":"refresh","text":"Refresh","translatable":true}]""");
      }
      void onUiEvent(const string &in id, const string &in action, const string &in value) {
        if (id == "refresh")
          ui::setValue("name", editor::mapName());
      }
    )",
                             configure)) {
      return false;
    }

    m_plugin.view().setValue("name", mapName());
    if (!edit) {
      return true;
    }
  }

  m_savedLayout = m_plugin.source();
  if (!edit && (m_savedLayout.empty() || m_savedLayout == "[]")) {
    return true;
  }

  showPlugin(edit);
  return m_panel.isOpen();
}

ore::script::CommandEditors EditorTools::commandEditors() {
  return ore::script::CommandEditors::resolve([this, lifetime = std::weak_ptr{m_lifetime}] {
    std::vector<const ore::script::PluginUi*> providers;
    if (lifetime.expired()) {
      return providers;
    }

    for (const auto& [path, plugin] : m_managed) {
      if (!std::ranges::contains(m_pendingStops, path)) {
        providers.push_back(&plugin.runtime);
      }
    }

    providers.push_back(&m_editor.preview());
    providers.push_back(&m_plugin);
    return providers;
  });
}

std::vector<std::pair<std::string, std::string>> EditorTools::fileExtensions() const {
  std::vector<std::pair<std::string, std::string>> extensions;
  // Stopped runtimes can still be alive until the end of the dispatch frame.
  for (const auto& [manifest, plugin] : m_managed) {
    if (std::ranges::contains(m_pendingStops, manifest)) {
      continue;
    }

    const auto name = manifest.parent_path().filename().string();
    for (auto& suffix : plugin.runtime.fileExtensions()) {
      extensions.emplace_back(name, std::move(suffix));
    }
  }

  return extensions;
}

void EditorTools::projectOpened() {
  m_projectOpen = true;
  for (auto& [path, plugin] : m_managed) {
    if (plugin.actions.revision == plugin.runtime.revision()) {
      plugin.runtime.projectOpened();
    }
  }

  if (m_scriptActions.revision == m_plugin.revision()) {
    m_plugin.projectOpened();
  }

  if (m_previewActions.revision == m_editor.preview().revision()) {
    m_editor.preview().projectOpened();
  }
}

void EditorTools::projectClosed() {
  if (!m_projectOpen) {
    return;
  }

  m_projectOpen = false;
  for (auto& [path, plugin] : m_managed) {
    plugin.runtime.projectClosed();
  }

  m_plugin.projectClosed();
  m_editor.preview().projectClosed();
}

void EditorTools::updatePluginActions(DatabaseEditor& database, glacier::ToolBar& drawing, glacier::ToolBar& plugins, glacier::ActionGroup& brushes, glacier::Action& pencil, glacier::Menu& draw,
                                      PluginBrush& brush, const std::function<void()>& showMap) {
  const auto detach = [&](ore::script::PluginUi& runtime, PluginActions& actions) {
    if (brush.belongsTo(runtime)) {
      brush.select();
      pencil.setChecked(true);
    }

    for (auto& button : actions.tools) {
      drawing.removeAction(button.get());
    }

    for (auto& button : actions.commands) {
      plugins.removeAction(button.get());
    }

    actions = {};
  };

  // A manager click may arrive during window dispatch. Retire callbacks and brush pointers
  // at the next frame boundary before the runtime delivers onProjectClosed and onUnload.
  for (const auto& path : m_pendingStops) {
    auto it = m_managed.find(path);
    if (it == m_managed.end()) {
      continue;
    }

    database.removePluginTabs(it->second.runtime);
    detach(it->second.runtime, it->second.actions);
    m_managed.erase(it);
  }

  m_pendingStops.clear();
  const auto refresh = [&](ore::script::PluginUi& runtime, PluginActions& actions) {
    const bool changed = actions.revision != runtime.revision();
    if (changed) {
      detach(runtime, actions);
      actions.revision = runtime.revision();
      if (m_projectOpen) {
        runtime.projectOpened();
      }

      database.updatePluginTabs(runtime);
      for (const auto& id : runtime.mapTools()) {
        PluginBrush::Tools::Tool tool;
        if (!runtime.describeTool(id, tool)) {
          continue;
        }

        const bool image = tool.icon.contains('.') || tool.icon.contains('/');
        auto& button = actions.tools.emplace_back(std::make_unique<glacier::Action>(tool.icon.empty() || image ? tool.name : tool.icon + " " + tool.name));
        if (image) {
          button->setIcon(runtime.actionImage(tool.icon));
        }

        button->setToolTip(tool.description);
        brushes.addAction(button.get());
        drawing.addAction(button.get());
        // The startup script is fixed for the life of the main menu.
        if (&runtime == &m_plugin) {
          draw.addAction(button.get());
        }

        button->triggered.connect([&runtime, &brush, showMap, tool](bool) {
          showMap();
          brush.select(&runtime, tool);
        });
      }
    }

    for (const auto& action : actions.tools) {
      action->setEnabled(m_projectOpen);
    }

    if (changed || !actions.commands.empty()) {
      const auto commands = runtime.actions();
      for (size_t i = 0; i < commands.size(); ++i) {
        const auto& command = commands[i];
        if (i == actions.commands.size()) {
          auto& button = actions.commands.emplace_back(std::make_unique<glacier::Action>(command.label));
          button->setToolTip(command.description);
          if (!command.icon.empty()) {
            button->setIcon(runtime.actionImage(command.icon));
          }

          button->setCheckable(true);
          button->triggered.connect([&runtime, id = command.id](bool) {
            runtime.trigger(id);
          });

          plugins.addAction(button.get());
        }

        actions.commands[i]->setChecked(command.checked);
      }
    }

    runtime.drawPlugin();
  };

  for (auto& [path, plugin] : m_managed) {
    refresh(plugin.runtime, plugin.actions);
  }

  refresh(m_plugin, m_scriptActions);
  refresh(m_editor.preview(), m_previewActions);
  plugins.setVisible(drawing.isVisible() && !plugins.items().empty());
}

bool EditorTools::openDebuggers() {
  return m_tileDebug.isEnabled() && m_messages && m_tileWindow.open() && m_pluginWindow.open();
}

void EditorTools::updateTileInfo(int cell) {
  if (!m_map.document.count || !width()) {
    return;
  }

  if (cell >= 0 && cell < m_map.document.count) {
    m_cell = cell;
  }

  if (m_cell >= m_map.document.count) {
    m_cell = 0;
  }

  int row = 0;
  updateDebugRow(*m_tileInfo, row++, {glacier::tr("Position"), std::format("{}, {}", m_cell % width(), m_cell / width()), "", ""});
  for (int layer = 0; layer < 4; ++layer) {
    const auto tile = m_map.layers[layer].cells()[m_cell];
    const unsigned flags = size_t(tile) < m_map.tiles.flags.size() ? m_map.tiles.flags[tile] : 0;
    updateDebugRow(*m_tileInfo, row++,
                   {glacier::trFormat("Tile {}", layer + 1), std::to_string(tile), std::format("0x{:04X}", flags),
                    tile ? (m_map.tiles.isUpper(tile) ? glacier::tr("Upper") : glacier::tr("Lower")) : glacier::tr("Empty")});
  }

  updateDebugRow(*m_tileInfo, row++, {glacier::tr("Shadow"), std::to_string(m_map.layers[4].cells()[m_cell]), "", ""});
  updateDebugRow(*m_tileInfo, row++, {glacier::tr("Region"), std::to_string(m_map.document.cells()[m_cell]), "", ""});
}

void EditorTools::update(glacier::render::Renderer& renderer, const glacier::Theme& theme, int cell) {
  m_managerWindow.update(renderer, theme, m_manager);
  if (std::exchange(m_closeManager, false)) {
    m_managerWindow.close();
  }

  for (auto& [path, plugin] : m_managed) {
    if (plugin.panel && plugin.panel->isOpen()) {
      plugin.panel->update(renderer, theme, plugin.runtime);
    }
  }

  m_development.update(renderer, theme, m_editor);
  m_panel.update(renderer, theme, m_plugin);
  m_panel.setModified(m_plugin.source() != m_savedLayout);
  if (m_tileWindow.isOpen()) {
    updateTileInfo(cell);
    m_tileWindow.update(renderer, theme, *m_tileInfo);
  }

  if (m_pluginWindow.isOpen()) {
    std::vector<glacier::Diagnostic> entries;
    entries.append_range(m_editor.preview().diagnostics().entries());
    for (auto& [path, plugin] : m_managed) {
      entries.append_range(plugin.runtime.diagnostics().entries());
    }

    updateDiagnostics(*m_messages, m_plugin.diagnostics().entries(), entries);
    m_pluginWindow.update(renderer, theme, *m_messages);
  }
}
} // namespace editor
