#pragma once

#include "angelscript.h"
#include "Editor/App/AboutDialog.hpp"
#include "Editor/App/Managers/NWJSVersionManager.hpp"
#include "Editor/App/Process.hpp"
#include "Editor/App/Settings/SettingsDialog.hpp"
#include "Editor/App/Undo/UndoGroup.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Events/EventEditor.hpp"
#include "Editor/Events/EventListView.hpp"
#include "Editor/Events/EventSearcher.hpp"
#include "Editor/Map/MapEditor.hpp"
#include "Editor/Map/MapListView.hpp"
#include "Editor/Project/CreateNewProjectDialog.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Scripting/Plugins/PluginLogDialog.hpp"
#include "Editor/Scripting/Plugins/PluginManagerDialog.hpp"
#include "Editor/Scripting/Plugins/ScriptDebuggerDialog.hpp"
#include "Editor/Tools/JSONInspector.hpp"
#include "Editor/Widgets/ImGuiExt/DockLayout.hpp"
#include "Editor/Widgets/ImGuiExt/StatusBar.hpp"
#include "Editor/Widgets/ImGuiExt/ToolBar.hpp"

#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Map/TilesetTilePicker.hpp"

#include "Database/Database.hpp"
#include "Database/MapInfos.hpp"
#include "Editor/App/Translator/TranslatorDialog.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

class CreateNewProjectDialog;
class DebuggerApp;
class LibLCF;
enum class EditMode {
  Map,
  Event,
};

enum class DrawTool {
  Pencil,
  Rectangle,
  Ellipse,
  Flood_Fill,
  Shadow_Pen,
  Eraser,
};

enum class ToolbarCategory {
  File,
  UI,
  MapOperation,
};

class asIScriptFunction;
class MainWindow {
public:
  class ToolbarButton {
  public:
    ToolbarButton(const std::string& id, const ToolbarCategory category, asIScriptFunction* func);
    ~ToolbarButton();
    ToolbarButton(const ToolbarButton&) = delete;
    ToolbarButton& operator=(const ToolbarButton&) = delete;
    const std::string& id() const { return m_id; }
    ToolbarCategory category() const { return m_category; }

    void callOnClicked() const;

  private:
    std::string m_id;
    ToolbarCategory m_category;
    asIScriptFunction* m_func;
    void* m_callbackObject = nullptr;
    asITypeInfo* m_callbackObjectType = nullptr;
  };
  MainWindow();
  ~MainWindow();

  bool load(std::string_view filePath, std::string_view basePath);
  void save();
  /**
   * Closes the project right away, discarding unsaved changes. Use requestClose() to give the user a chance to save.
   */
  void close();

  /**
   * Closes the project the way closing a document works in Qt: when it has unsaved changes the user is asked whether
   * to save them first, and once it's closed @p then is called, to quit or open another project.
   *
   * While a modal dialog is open closing waits for it to be closed, the dialog would otherwise be left editing a
   * project that's gone. Cancelling the save prompt or the save drops the request without calling @p then. Requesting
   * again while closing replaces what @p then does afterwards.
   */
  void requestClose(std::function<void()> then = {});
  [[nodiscard]] bool isClosing() const { return m_closeRequest.has_value(); }

  /**
   * Whether the project was closed since the last call, so the application can go back to the default window layout.
   */
  [[nodiscard]] bool takeLayoutResetRequest() { return std::exchange(m_layoutResetRequested, false); }

  [[nodiscard]] bool isLoaded() const { return m_isLoaded; }
  [[nodiscard]] bool isValid() const { return m_isValid; }
  [[nodiscard]] const std::string& version() const { return m_database->projectVersion; }

  void draw();
#if 0
  void drawTileInfo(MapRenderer::MapLayer& mapLayer, int z);
#endif
  void handleOpenFile();
  void handleCreateNewProject();
  void handleUndo();
  void handleRedo();

  EditMode editMode() const { return m_editMode; }

  void enterMapEditMode() {
    if (m_editMode == EditMode::Map) {
      return;
    }

    // TODO: Fully implement
    m_editMode = EditMode::Map;
  }

  void enterEventEditMode() {
    if (m_editMode == EditMode::Event) {
      return;
    }

    // TODO: Fully implement
    m_editMode = EditMode::Event;
  }

  MapEditor* mapEditor() { return &m_mapEditor; }
  void setDrawTool(DrawTool tool) { m_drawTool = tool; }
  DrawTool drawTool() const { return m_drawTool; }

  MapInfo* currentMapInfo() { return m_mapListView.currentMapInfo(); }
  const MapInfo* currentMapInfo() const { return m_mapListView.currentMapInfo(); }

  void setMap(MapInfo& in);

  Map* currentMap() { return m_mapEditor.map(); }

  const Map* currentMap() const { return m_mapEditor.map(); }

  DatabaseEditor* databaseEditor() { return m_databaseEditor.has_value() ? &m_databaseEditor.value() : nullptr; }
  const DatabaseEditor* databaseEditor() const { return m_databaseEditor.has_value() ? &m_databaseEditor.value() : nullptr; }

  /**
   * Every document's undo history. The database, which includes the map list, has one stack and each map has one.
   */
  [[nodiscard]] UndoGroup& undoGroup() { return m_undoGroup; }
  [[nodiscard]] UndoStack& databaseUndoStack();
  [[nodiscard]] UndoStack& mapUndoStack(int mapId);
  static std::string mapUndoDocument(int mapId);
  void updateActiveUndoStack();
  static constexpr auto DatabaseUndoDocument = "database";

  std::vector<std::optional<Event>> events() { return currentMap()->events(); }
  std::vector<std::optional<Event>> events() const { return currentMap()->events(); }

  Database& database() { return m_database.value(); }
  const Database& database() const { return m_database.value(); }

  const TilesetTilePicker& tilesetPicker() const { return m_tilesetPicker; }

  void openMapProperties(MapInfo* mapInfo) {
    m_mapProperties.setMapInfo(mapInfo);
    m_mapProperties.setOpen(true);
  }

  void addToolbarButton(const std::string& id, ToolbarCategory category, asIScriptFunction* func);
  static void RegisterBindings();

  static MainWindow* instance() { return m_instance; }

  void loadTransientSettings();

  bool transientSettingsLoaded() const { return m_transientSettingsLoaded; }
  bool databaseValid() const { return m_database.has_value(); }

  void preRender() { m_mapEditor.preRender(); }

  void clearToolbarButtons();
  [[nodiscard]] ImGui::ToolBarManager& toolBars() { return m_toolBars; }
  [[nodiscard]] ImGui::StatusBar& statusBar() { return m_statusBar; }

private:
  void onDatabaseReady();
  void onDatabaseModified();
  void updateTitle();

  void drawMenu();
  void setupToolBars();
  void setupStatusBar();
  void drawQueueStatus();
  void drawCloseRequest();
  void finishClose();
  void openProject(const std::string& filePath, const std::string& basePath);
  void createProject(const std::string& projectName, const std::string& gameTitle, bool isMZ, bool copyExample);
  void drawCreateNewProjectPopup();
  void drawTileDebugger();
  void handleKeyboardShortcuts();
  SettingsDialog m_settingsDialog;
  PluginManagerDialog m_pluginManagerDialog{EditorPluginManager::instance()};
  PluginLogDialog m_pluginLogDialog{EditorPluginManager::instance().log()};
  ScriptDebuggerDialog m_scriptDebuggerDialog;
  void onShowPluginInLog(const std::string& identifier) { m_pluginLogDialog.showPlugin(identifier); }
  void onShowInDebugger(const ScriptLocation& location) { m_scriptDebuggerDialog.showLocation(location); }
  MapListView m_mapListView;
  MapProperties m_mapProperties;
  MapEditor m_mapEditor;
  EventListView m_eventListView;
  TilesetTilePicker m_tilesetPicker;
  EventSearcher m_eventSearcher;
  // LibLCF pulls in all of liblcf, it stays out of this header
  std::unique_ptr<LibLCF> m_libLCF;
  UndoGroup m_undoGroup;
  TranslatorDialog m_translator;
  bool m_isValid = false;
  bool m_isLoaded = false;
  bool m_isModified = false;
  bool m_transientSettingsLoaded = false;

  // Buttons added by scripts, each one is an action on the toolbar for its category
  std::vector<std::shared_ptr<ToolbarButton>> m_toolbarButtons;
  ImGui::ToolBarManager m_toolBars{"MainWindow"};
  ImGui::StatusBar m_statusBar{"MainWindow"};
  CreateNewProjectDialog m_createNewProject;
  AboutDialog m_aboutDialog;
  JSONInspector m_jsonInspector;

  std::optional<Database> m_database;

  std::optional<DatabaseEditor> m_databaseEditor;

  EditMode m_editMode = EditMode::Event;
  DrawTool m_drawTool = DrawTool::Pencil;

  bool m_showDemoWindow{};
  bool m_showAboutWindow{};
  bool m_showTileDebug{false};

  bool m_titleNeedsUpdate{false};
  bool m_layoutResetRequested{false};

  enum class CloseStage {
    WaitingForDialogs,
    Confirming,
    Saving,
    Closing,
  };
  struct CloseRequest {
    CloseStage stage;
    std::function<void()> then;
    bool waitingNotified{false};
  };
  std::optional<CloseRequest> m_closeRequest;

  // Set by the file dialog, which may call back from another thread, and opened from draw()
  std::mutex m_projectToOpenMutex;
  std::optional<std::pair<std::string, std::string>> m_projectToOpen;
  static MainWindow* m_instance;
  // Bump the version whenever the default layout changes, saved layouts from older versions are replaced by it
  // Version 2 reserved the central area for the map editor and the database editor
  ImGui::DockLayout m_dockLayout{"MainWindowGroup", 2};

  std::optional<Process> m_playTestProcess;
  void startPlayTest();
  [[nodiscard]] bool canPlayTest() const;

#if ORE_GAME_DEBUGGER
  // Play-test game debugger, a window of its own; opened with each play-test
  // (setting "openGameDebuggerOnPlayTest") and kept open after the game exits.
  void openGameDebugger(std::uint16_t port);
  void drawGameDebugger();
  std::unique_ptr<DebuggerApp> m_gameDebugger;
  bool m_gameDebuggerOpen{false};
  std::uint16_t m_playTestPort{9222};
#endif
};