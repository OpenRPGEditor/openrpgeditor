#include "Editor/App/MainWindow.hpp"

#include "Database/Serializable/FileQueue.hpp"
#include "Database/Versions.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/Tools/JSONInspector.hpp"
#include "Editor/Project/Import/LCF_Importer.hpp"
#include "Editor/Project/Import/LibLCF.hpp"
#if ORE_GAME_DEBUGGER
#include "Editor/Tools/GameDebugger/DebuggerApp.hpp"
#endif
#include "Editor/App/Managers/MapToolsManager.hpp"
#include "Editor/App/Managers/NotificationCenter.hpp"
#include "Editor/App/Managers/SettingsManager.hpp"
#include "Editor/App/Settings/GeneralSettingsTab.hpp"
#include "Editor/App/Settings/PluginSettingsTab.hpp"
#include "Editor/App/Settings/RPGMakerLocationAndVersionTab.hpp"
#include "Editor/App/Settings/UISettingsTab.hpp"
#include "Editor/App/Utils.hpp"
#include "Editor/App/Window.hpp"
#include "Editor/Scripting/ScriptEngine.hpp"
#include "Utils/Log.hpp"
#include <ImGuiNotify.hpp>

#include "IconsFontAwesome6.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_stacklayout.h"
#include "Editor/App/Translator/Translator.hpp"

#include <algorithm>
#include <array>
#include <clip.h>
#include <fstream>
#include <mutex>
#include <string_view>

using namespace std::literals::string_view_literals;

namespace {
constexpr auto DefaultPackageName = "untitled-game"sv;
constexpr size_t MaxPackageNameLength = 214;

constexpr bool isPackageNameCharacter(const char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~'; }

// package.json names are lowercase, URL safe, don't start with '.' or '_' and are at most 214 characters
bool isValidPackageName(const std::string_view name) {
  return !name.empty() && name.size() <= MaxPackageNameLength && name.front() != '.' && name.front() != '_' && std::ranges::all_of(name, isPackageNameCharacter);
}

// Turns a game title into a package.json name, "My Game!" becomes "my-game"
std::string packageNameFromTitle(const std::string_view title) {
  std::string name;
  for (const char c : title) {
    if (const char lower = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; isPackageNameCharacter(lower)) {
      name += lower;
    } else if (!name.empty() && name.back() != '-') {
      name += '-';
    }
  }
  while (!name.empty() && (name.front() == '.' || name.front() == '_' || name.front() == '-')) {
    name.erase(name.begin());
  }
  if (name.size() > MaxPackageNameLength) {
    name.resize(MaxPackageNameLength);
  }
  while (!name.empty() && name.back() == '-') {
    name.pop_back();
  }
  return name.empty() ? std::string(DefaultPackageName) : name;
}
} // namespace

MainWindow* MainWindow::m_instance = nullptr;
MainWindow::MainWindow()
: m_mapListView(this)
, m_mapEditor(this)
, m_eventListView(this)
, m_tilesetPicker(this)
, m_eventSearcher(this)
, m_libLCF(std::make_unique<LibLCF>(this)) {
  m_settingsDialog.addTab(new GeneralSettingsTab());
  m_settingsDialog.addTab(new UISettingsTab());
  m_settingsDialog.addTab(new RPGMakerLocationAndVersionTab());
#if !ORE_DISABLE_SCRIPTING
  m_settingsDialog.addTab(new PluginSettingsTab());
  m_pluginManagerDialog.showInLog.connect<&MainWindow::onShowPluginInLog>(this);
  m_pluginManagerDialog.openInDebugger.connect<&MainWindow::onShowInDebugger>(this);
  m_pluginLogDialog.locationClicked.connect<&MainWindow::onShowInDebugger>(this);
#endif

  m_dockLayout.addDockWidget(ImGui::DockArea::Center, "###mapeditor");
  m_dockLayout.addDockWidget(ImGui::DockArea::Center, "###databaseeditor");
  m_dockLayout.setCentralWidget("###mapeditor");
  setupToolBars();
  setupStatusBar();
  m_dockLayout.addDockWidget(ImGui::DockArea::Left, "###events", .20f);
  m_dockLayout.tabifyDockWidget("###events", "###tilesets");
  m_dockLayout.splitDockWidget("###events", "###maps", ImGuiDir_Down, .60f);
  m_dockLayout.addDockWidget(ImGui::DockArea::Right, "###map_properties", .20f);
  m_instance = this;
}

MainWindow::~MainWindow() { m_instance = nullptr; }

MainWindow::ToolbarButton::ToolbarButton(const std::string& id, const ToolbarCategory category, asIScriptFunction* func)
: m_id(id)
, m_category(category)
, m_func(func) {

  if (func && func->GetFuncType() == asFUNC_DELEGATE) {
    m_callbackObject = func->GetDelegateObject();
    m_callbackObjectType = func->GetDelegateObjectType();
    m_func = func->GetDelegateFunction();
    ScriptEngine::instance().engine()->AddRefScriptObject(m_callbackObject, m_callbackObjectType);
    (void)m_func->AddRef();
    (void)func->Release();
  } else {
    m_func = func;
  }
}

MainWindow::ToolbarButton::~ToolbarButton() {
  if (m_func) {
    if (m_callbackObject && m_callbackObjectType) {
      ScriptEngine::instance().engine()->ReleaseScriptObject(m_callbackObject, m_callbackObjectType);
    }
    (void)m_func->Release();
  }
}

void MainWindow::ToolbarButton::callOnClicked() const {
  if (!m_func) {
    return;
  }

  if (const auto ctx = ScriptEngine::instance().prepareContextFromPool(m_func)) {
    if (m_callbackObject != nullptr) {
      ctx->SetObject(m_callbackObject);
    }
    ScriptEngine::executeCall(ctx);
    ScriptEngine::instance().returnContextToPool(ctx);
  }
}

bool MainWindow::load(std::string_view filePath, std::string_view basePath) {
  if (!std::filesystem::exists(filePath)) {
    ImGui::InsertNotification({ImGuiToastType::Error, trNOOP("Unable to open project:\n%s"), filePath.data()});
    auto mru = SettingsManager::instance().getValue<std::deque<std::pair<std::string, std::string>>>("mru", {});
    if (const auto it = std::ranges::find_if(mru, [&filePath](const auto& pair) { return pair.first == filePath; }); it != mru.end()) {
      mru.erase(it);
      SettingsManager::instance().setValue("mru", mru);
    }
    return false;
  }
  close();

  std::string version;
  std::ifstream file(filePath.data());
  std::getline(file, version);
  Utils::trim(version);

  bool isMZ = false;
  m_isValid = std::ranges::find(KnownRPGMVVersions, version) != KnownRPGMVVersions.end();
  if (!m_isValid) {
    m_isValid = std::ranges::find(KnownRPGMZVersions, version) != KnownRPGMZVersions.end();
    isMZ = true;
  }
  if (!m_isValid) {
    APP_ERROR("Invalid project version {}", version);
    return false;
  }
  APP_INFO("Got project for {}", version);
  FileQueue::instance().reset();
  FileQueue::instance().setBasepath(basePath);
  ResourceManager::instance()->setBasepath(basePath);
  m_databaseEditor.emplace();
  m_databaseEditor->onReady.connect<&MainWindow::onDatabaseReady>(this);

  m_database.emplace(basePath, filePath, version, isMZ);
  m_database->databaseModified().connect<&MainWindow::onDatabaseModified>(this);
  m_database->load();

  return true;
}

void MainWindow::save() {
  if (!m_database) {
    return;
  }
  size_t len = 0;
  const auto state = ImGui::SaveIniSettingsToMemory(&len);
  TransientSettingsManager::instance().setValue("imguiState", std::string(state, len));
  m_database->system->setVersionId(floor(rand() * 100000000));
  m_database->serializeProject();
  // What's being saved is where every document's history is clean now
  m_undoGroup.setCleanAll();
  if (const auto projectPath = m_database->basePath / "package.json"; exists(projectPath)) {
    nlohmann::ordered_json package;
    if (std::ifstream file(projectPath); file.good()) {
      package = nlohmann::ordered_json::parse(file, nullptr, false);
    }

    if (package.is_object()) {
      // Names written by older versions could be the game title as is, those aren't valid and get replaced
      if (!package.contains("name") || !package["name"].is_string() || !isValidPackageName(package["name"].get<std::string>())) {
        package["name"] = packageNameFromTitle(m_database->system->gameTitle());
      }
      if (package.contains("window") && package["window"].is_object()) {
        package["window"]["title"] = m_database->system->gameTitle();
      }

      if (std::ofstream file(projectPath); file.good()) {
        file << package.dump(4);
      }
    }
  }
}

void MainWindow::close() {
  if (m_database) {
    m_layoutResetRequested = true;
#if !ORE_DISABLE_SCRIPTING
    // While plugins can still see the project
    EditorPluginManager::instance().projectClosed();
#endif
  }
  FileQueue::instance().reset();

  m_undoGroup.clear();

  /* Default initialize all of these */
  m_databaseEditor.reset();

  m_jsonInspector.closeFile(false);
  m_jsonInspector.setOpen(false);
  m_mapEditor.setMap(nullptr);
  m_mapListView.reset();
  m_database.reset();
  // Unload project translations
  m_translator.closeAllDocuments(false);
  (void)Translator::instance().save();
  Translator::instance().clear();

  m_isLoaded = false;
  m_transientSettingsLoaded = false;

  App::APP->getWindow()->setTitle(kApplicationTitle);
}

void MainWindow::requestClose(std::function<void()> then) {
  if (m_closeRequest) {
    // Already closing, what to do afterwards follows the latest request, quitting after asking to close the project quits
    if (then) {
      m_closeRequest->then = std::move(then);
    }
    return;
  }
  m_closeRequest = CloseRequest{.stage = CloseStage::WaitingForDialogs, .then = std::move(then)};
}

void MainWindow::finishClose() {
  // The request goes before calling back, a callback opening another project may close this one again
  auto then = std::move(m_closeRequest->then);
  m_closeRequest.reset();
  close();
  if (then) {
    then();
  }
}

void MainWindow::drawCloseRequest() {
  if (!m_closeRequest) {
    return;
  }

  if (m_closeRequest->stage == CloseStage::WaitingForDialogs) {
    // Closing under an open modal would pull the project out from under it, so closing waits for it to be dealt with
    if (ImGuiWindow* modal = ImGui::FindBlockingModal(nullptr)) {
      if (!m_closeRequest->waitingNotified) {
        m_closeRequest->waitingNotified = true;
        ImGui::FocusWindow(modal);
        ImGui::InsertNotification({ImGuiToastType::Info, trNOOP("The project will close once the open dialog is closed.")});
      }
      return;
    }
    const bool needsSave = m_database && m_databaseEditor && m_databaseEditor->isReady() && m_database->isModified();
    m_closeRequest->stage = needsSave ? CloseStage::Confirming : CloseStage::Closing;
  }

  if (m_closeRequest->stage == CloseStage::Confirming) {
    if (!ImGui::IsPopupOpen("###save_changes")) {
      ImGui::OpenPopup("###save_changes");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    int ret = -1;
    if (ImGui::BeginPopupModal(std::format("{}###save_changes", trNOOP("Save changes?")).c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
      {
        ImGui::VBoxLayout mainLayout("##save_changes_inner", ImGui::GetContentRegionAvail());
        ImGui::TextUnformatted(trFormat("\"{0}\" at \"{1}\"\n"
                                        "Has unsaved changes, would you like to save?",
                                        m_database->system->gameTitle().empty() ? trNOOP("Untitled Project") : m_database->system->gameTitle(), m_database->basePath.generic_string())
                                   .c_str());
        {
          ImGui::HBoxLayout buttonLayout("###save_changes_buttons_outer");
          ImGui::Checkbox(trNOOP("Generate `js/Constants.js`"), &m_database->gameConstants->generateJS);
          ImGui::SetItemTooltip("%s", trNOOP("Generates a Javascript file with constants for any element defined\n"
                                             "`Database Editor -> Game Constants`\n"
                                             "This could take a few minutes."));
          buttonLayout.addStretch();
          ret = ImGui::ButtonGroup("###save_changes_buttons", {trNOOP("Yes"), trNOOP("No"), trNOOP("Cancel")});
        }
      }
      if (ret != -1) {
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }

    if (ret == 0) {
      if (m_database->gameConstants->generateJS) {
        // The constants need every map, clear out anything still loading and load them all
        FileQueue::instance().reset();
        m_database->mapInfos->loadAllMaps();
      }
      save();
      m_closeRequest->stage = CloseStage::Saving;
    } else if (ret == 1) {
      m_closeRequest->stage = CloseStage::Closing;
    } else if (ret == 2) {
      m_closeRequest.reset();
      return;
    }
  }

  if (m_closeRequest->stage == CloseStage::Saving) {
    if (!FileQueue::instance().hasTasks()) {
      m_closeRequest->stage = CloseStage::Closing;
    } else {
      if (!ImGui::IsPopupOpen("###saving_project")) {
        ImGui::OpenPopup("###saving_project");
      }
      ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5f, .5f});
      if (ImGui::BeginPopupModal(std::format("{}###saving_project", trNOOP("Saving...")).c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        drawQueueStatus();
        if (ImGui::Button(trNOOP("Cancel"))) {
          // The project stays open with whatever didn't get saved still unsaved
          FileQueue::instance().reset();
          m_closeRequest.reset();
          ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
      }
      return;
    }
  }

  if (m_closeRequest->stage == CloseStage::Closing) {
    finishClose();
  }
}

void MainWindow::openProject(const std::string& filePath, const std::string& basePath) {
  requestClose([this, filePath, basePath] { load(filePath, basePath); });
}

namespace {
bool experimentalFeaturesEnabled() {
#ifndef DEBUG
  return SettingsManager::instance().getValue<bool>("enableExperimentalFeatures", false);
#else
  return true;
#endif
}

const char* toolBarId(const ToolbarCategory category) {
  switch (category) {
  case ToolbarCategory::File:
    return "file";
  case ToolbarCategory::UI:
    return "mode";
  case ToolbarCategory::MapOperation:
    return "draw";
  }
  return "file";
}
} // namespace

void MainWindow::setupToolBars() {
  auto& file = m_toolBars.addToolBar(ImGui::ToolBarArea::Top, "file", trNOOP("File"));
  file.addAction({.text = ICON_FA_FILE,
                  .toolTipTitle = trNOOP("New Project"),
                  .toolTip = trNOOP("Creates a new project. [EXPERIMENTAL]"),
                  .triggered = [this] { handleCreateNewProject(); },
                  .enabled = experimentalFeaturesEnabled});
  file.addAction({.text = ICON_FA_FOLDER_OPEN, .toolTipTitle = trNOOP("Open Project"), .toolTip = trNOOP("Opens an existing project."), .triggered = [this] { handleOpenFile(); }});
  file.addAction({.text = ICON_FA_FLOPPY_DISK,
                  .toolTipTitle = trNOOP("Save Project"),
                  .toolTip = trNOOP("Saves the project. [EXPERIMENTAL]"),
                  .triggered = [this] { save(); },
                  .enabled = [this] { return experimentalFeaturesEnabled() && m_database; }});

  auto& edit = m_toolBars.addToolBar(ImGui::ToolBarArea::Top, "edit", trNOOP("Edit"));
  edit.addAction({.text = ICON_FA_SCISSORS, .toolTipTitle = trNOOP("Cut")});
  edit.addAction({.text = ICON_FA_COPY, .toolTipTitle = trNOOP("Copy")});
  edit.addAction({.text = ICON_FA_PASTE, .toolTipTitle = trNOOP("Paste")});
  edit.addSeparator();
  edit.addAction({.text = ICON_FA_ARROW_ROTATE_LEFT, .toolTipTitle = trNOOP("Undo"), .triggered = [this] { handleUndo(); }, .enabled = [this] { return m_undoGroup.canUndo(); }});
  edit.addAction({.text = ICON_FA_ARROW_ROTATE_RIGHT, .toolTipTitle = trNOOP("Redo"), .triggered = [this] { handleRedo(); }, .enabled = [this] { return m_undoGroup.canRedo(); }});

  auto& mode = m_toolBars.addToolBar(ImGui::ToolBarArea::Top, "mode", trNOOP("Mode"));
  mode.addAction({.text = ICON_FA_MAP,
                  .toolTipTitle = trNOOP("Map"),
                  .toolTip = trNOOP("Switch to Map Edit mode."),
                  .triggered = [this] { enterMapEditMode(); },
                  .checked = [this] { return m_editMode == EditMode::Map; }});
  mode.addAction({.text = ICON_FA_CHESS_PAWN,
                  .toolTipTitle = trNOOP("Event"),
                  .toolTip = trNOOP("Switch to Event Edit mode."),
                  .triggered = [this] { enterEventEditMode(); },
                  .checked = [this] { return m_editMode == EditMode::Event; }});
  mode.addAction({.text = ICON_FA_EYE,
                  .toolTipTitle = trNOOP("Game Preview"),
                  .toolTip = trNOOP("Toggles Game Preview mode."),
                  .triggered = [this] { m_mapEditor.togglePrisonMode(); },
                  .checked = [this] { return m_mapEditor.prisonMode(); }});

  auto& draw = m_toolBars.addToolBar(ImGui::ToolBarArea::Top, "draw", trNOOP("Drawing Tools"));
  const auto addTool = [this, &draw](const char* icon, const char* title, const char* toolTip, const DrawTool tool) {
    draw.addAction({.text = icon,
                    .toolTipTitle = title,
                    .toolTip = toolTip,
                    .triggered = [this, tool] { setDrawTool(tool); },
                    .enabled = [this] { return m_editMode == EditMode::Map; },
                    .checked = [this, tool] { return m_drawTool == tool; }});
  };
  addTool(ICON_FA_PENCIL, trNOOP("Pencil"), "", DrawTool::Pencil);
  addTool(ICON_FA_SQUARE, trNOOP("Rectangle"), "", DrawTool::Rectangle);
  addTool(ICON_FA_BUCKET, trNOOP("Flood Fill"), "", DrawTool::Flood_Fill);
  addTool(ICON_FA_PEN, trNOOP("Shadow Pen"), trNOOP("Adds or removes shadows of walls"), DrawTool::Shadow_Pen);
  addTool(ICON_FA_ERASER, trNOOP("Eraser"), trNOOP("Erases tiles at a given point"), DrawTool::Eraser);

  auto& game = m_toolBars.addToolBar(ImGui::ToolBarArea::Top, "game", trNOOP("Game"));
  game.addAction({.text = ICON_FA_PLAY,
                  .toolTipTitle = trNOOP("Play Test"),
                  .toolTip = trNOOP("Runs the game to test it."),
                  .triggered = [this] { startPlayTest(); },
                  .enabled = [this] { return canPlayTest(); }});
#if ORE_GAME_DEBUGGER
  game.addAction({.text = ICON_FA_BUG,
                  .toolTipTitle = trNOOP("Game Debugger"),
                  .toolTip = trNOOP("Shows and edits the running play-test: switches, variables, the map, the game state and its console."),
                  .triggered =
                      [this] {
                        if (m_gameDebugger && m_gameDebuggerOpen) {
                          m_gameDebuggerOpen = false;
                        } else {
                          openGameDebugger(m_playTestPort);
                        }
                      },
                  .checked = [this] { return m_gameDebugger && m_gameDebuggerOpen; }});
#endif
}

void MainWindow::clearToolbarButtons() {
  for (const auto& toolBar : m_toolBars.toolBars()) {
    toolBar->removeActions([](const ImGui::ToolBarAction& action) { return action.id.starts_with("plugin:"); });
  }
  m_toolbarButtons.clear();
}

void MainWindow::drawQueueStatus() {
  ImGui::VBoxLayout mainLayout("##filequeue_status_layout");
  {
    ImGui::HBoxLayout statusTextLayout("##filequeue_status_text");
    statusTextLayout.addStretch(0.5f);
    std::string message;
    if (FileQueue::instance().operationType() == ISerializable::Operation::Read) {
      message = trFormat("Proccessing {0} ({1} of {2}) for constants....", FileQueue::instance().currentTaskName(), FileQueue::instance().currentTaskNumber(), FileQueue::instance().totalTasks());
    } else if (FileQueue::instance().operationType() == ISerializable::Operation::Write) {
      message = trFormat("Saving {0} ({1} of {2})....", FileQueue::instance().currentTaskName(), FileQueue::instance().currentTaskNumber(), FileQueue::instance().totalTasks());
    }
    ImGui::TextUnformatted(message.c_str());
    statusTextLayout.addStretch(0.5f);
  }
  {
    ImGui::HBoxLayout statusProgressLayout("##filequeue_status_progress");
    statusProgressLayout.addStretch(0.5f);
    ImGui::ProgressBar(FileQueue::instance().progress() / 100.f, {-FLT_MIN, 0}, "");
    statusProgressLayout.addStretch(0.5f);
  }
}

void MainWindow::setupStatusBar() {
  m_statusBar.addWidget(
      "cursor",
      [this](float) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(m_mapEditor.cursorInfo().c_str());
      },
      0.f, [this] { return m_mapEditor.map() != nullptr; });

  // Loading and saving, which used to be a window of its own
  m_statusBar.addPermanentWidget(
      "file_queue",
      [this](float) {
        std::string message;
        if (FileQueue::instance().operationType() == ISerializable::Operation::Read) {
          message = trFormat("Loading {0} ({1} of {2})....", FileQueue::instance().currentTaskName(), FileQueue::instance().currentTaskNumber(), FileQueue::instance().totalTasks());
        } else if (FileQueue::instance().operationType() == ISerializable::Operation::Write) {
          message = trFormat("Saving {0} ({1} of {2})....", FileQueue::instance().currentTaskName(), FileQueue::instance().currentTaskNumber(), FileQueue::instance().totalTasks());
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(message.c_str());
        ImGui::ProgressBar(FileQueue::instance().progress() / 100.f, {ImGui::GetDPIScaledValue(150), 0}, "");
        if (ImGui::SmallButton(trNOOP("Cancel"))) {
          const bool loading = FileQueue::instance().operationType() == ISerializable::Operation::Read;
          FileQueue::instance().reset();
          // If we haven't finished loading the database, close the project
          if (loading && (!m_databaseEditor || !m_databaseEditor->isReady())) {
            close();
          }
        }
      },
      [this] { return FileQueue::instance().hasTasks() && !isClosing(); });

  m_statusBar.addPermanentWidget("map_scale", [this](float) {
    ImGui::BeginDisabled(!m_mapEditor.map());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(trNOOP("Scale:"));
    ImGui::SetNextItemWidth(ImGui::GetDPIScaledValue(120));
    if (float scale = m_mapEditor.zoom(); ImGui::SliderFloat("##map_scale", &scale, 0.25f, 4.f, "%.02f")) {
      m_mapEditor.setScale(static_cast<float>(static_cast<int>(scale * 4)) / 4);
    }
    ImGui::EndDisabled();
  });
}

void MainWindow::draw() {
  if (std::scoped_lock lock(m_projectToOpenMutex); m_projectToOpen) {
    const auto [filePath, basePath] = *std::exchange(m_projectToOpen, std::nullopt);
    openProject(filePath, basePath);
  }

  if (m_titleNeedsUpdate && m_database && m_database->system) {
    updateTitle();
  }

  bool playTestRunning = false;
  if (m_playTestProcess) {
    playTestRunning = !m_playTestProcess->exec();
    if (!playTestRunning) {
      m_playTestProcess.reset();
    }
  }

  // The menu, toolbars and anything else along the edges take their space out of the viewport's work area, and the dock
  // space gets what's left
  ImGui::BeginDisabled(playTestRunning);
  drawMenu();
  m_toolBars.drawTopArea();
  m_statusBar.draw();
  m_toolBars.drawSideAreas();
  ImGui::EndDisabled();

  ImGuiViewportP* viewport = static_cast<ImGuiViewportP*>(ImGui::GetMainViewport());
  const ImRect workRect = viewport->GetBuildWorkRect();
  ImGui::SetNextWindowPos(workRect.Min);
  ImGui::SetNextWindowSize(workRect.GetSize());
  ImGui::SetNextWindowViewport(viewport->ID);

  if (ImGui::Begin("MasterDockSpace", nullptr,
                   ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground)) {
    m_dockLayout.dockSpace();
    updateActiveUndoStack();

    ImGui::BeginDisabled(playTestRunning);
    m_settingsDialog.draw();
    m_eventSearcher.draw();
    m_libLCF->draw();
    m_translator.draw();

    m_mapEditor.draw();

    if (m_databaseEditor) {
      m_databaseEditor->draw();
    }

    if (m_editMode == EditMode::Map) {
      m_tilesetPicker.draw();
    } else {
      m_eventListView.draw();
    }

    m_mapListView.draw();

    if (const auto [closed, confirmed] = m_mapProperties.draw(); closed) {
      // TODO: handle revert?
    }
    ORE_CHECK_DEBUG_BEGIN()
    drawTileDebugger();

    if (m_showDemoWindow) {
      ImGui::ShowDemoWindow(&m_showDemoWindow);
    }
    ORE_CHECK_DEBUG_END()

    NWJSVersionManager::instance().draw();
#if !ORE_DISABLE_SCRIPTING
    m_pluginManagerDialog.draw();
    // Locations in the log open the debugger, which is only there in plugin developer mode
    m_pluginLogDialog.setLocationsClickable(EditorPluginManager::developerMode());
    m_pluginLogDialog.draw();
    m_scriptDebuggerDialog.draw();
#endif

    // The status bar shows the progress while there are tasks
    if ((!FileQueue::instance().hasTasks() || isClosing()) && FileQueue::instance().progress() >= 100.f) {
      FileQueue::instance().reset();
    }

    ImGui::RenderNotifications();

    drawCreateNewProjectPopup();
    EditorPluginManager::instance().callDraws();

    ImGui::EndDisabled();
#if ORE_GAME_DEBUGGER
    // After EndDisabled: the debugger stays usable while the game runs.
    drawGameDebugger();
#endif
    if (playTestRunning) {
      ImGui::GetWindowDrawList()->AddRectFilled({0, 0}, ImGui::GetWindowSize(), IM_COL32(0, 0, 0, 191));

      ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
      ImGui::Begin(std::format("{}###PlayTest", trNOOP("Game is running...")).c_str(), nullptr,
                   ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse);
      {
        if (ImGui::Button(trFormat("Close Process [{:08}]", m_playTestProcess->pid()).c_str())) {
          m_playTestProcess.reset();
        }
      }
      ImGui::End();
    }

    m_aboutDialog.draw();

    NotificationCenter::instance().draw();
    m_jsonInspector.draw();

    // Last, closing the project resets everything drawn above
    drawCloseRequest();
  }
  ImGui::End();
}

void MainWindow::drawCreateNewProjectPopup() {
  if (const auto [closed, confirmed] = m_createNewProject.draw(); closed && confirmed) {
    // The open project is closed first, asking to save it, and the new one is created once it's gone
    requestClose([this, projectName = std::string(m_createNewProject.projectName()), isMZ = m_createNewProject.projectType() == CreateNewProjectDialog::ProjectType::RPGMZ,
                  gameTitle = std::string(m_createNewProject.gameTitle()), copyExample = m_createNewProject.copyExample()] { createProject(projectName, gameTitle, isMZ, copyExample); });
  }
}

void MainWindow::createProject(const std::string& projectName, const std::string& gameTitle, const bool isMZ, const bool copyExampleProject) {
  static constexpr std::array<std::string_view, 24> directoryList{{
      "data"sv,           "editor"sv,      "fonts"sv,      "audio/bgm"sv,      "audio/bgs"sv,    "audio/me"sv,      "audio/se"sv,       "img/animations"sv, "img/battlebacks1"sv, "img/battlebacks2"sv,
      "img/characters"sv, "img/enemies"sv, "img/faces"sv,  "img/parallaxes"sv, "img/pictures"sv, "img/sv_actors"sv, "img/sv_enemies"sv, "img/system"sv,     "img/tilesets"sv,     "img/titles1"sv,
      "img/titles2"sv,    "js/libs"sv,     "js/plugins"sv, "movies"sv,
  }};

  // TODO: Add RPGMaker MZ example copy
  const auto projectPath = SettingsManager::instance().getValue<std::string>("projectBaseDirectory") / std::filesystem::path(projectName);

  if (create_directories(projectPath)) {
    for (const auto& directory : directoryList) {
      create_directories(projectPath / directory);
    }

    auto projectFilePath = projectPath / (isMZ ? std::filesystem::path("Game.rmmzproject") : std::filesystem::path("Game.rpgproject"));
    std::ofstream projectFile(projectFilePath);
    std::string version;
    if (isMZ) {
      const auto v = SettingsManager::instance().getValue("rpgMakerMZVersion", -1);
      version = v != -1 ? KnownRPGMZVersions[v] : KnownRPGMZVersions[KnownRPGMZVersions.size() - 1];
    } else {
      const auto v = SettingsManager::instance().getValue("rpgMakerMVVersion", -1);
      version = v != -1 ? KnownRPGMVVersions[v] : KnownRPGMVVersions[KnownRPGMVVersions.size() - 1];
    }
    projectFile << version << std::endl;
    FileQueue::instance().reset();
    FileQueue::instance().setBasepath(projectPath.generic_string());
    if (copyExampleProject) {
      // TODO: Locale
      std::filesystem::path examplePath;
      if (!isMZ) {
        examplePath = std::filesystem::path(SettingsManager::instance().getValue<std::string>("rpgMakerMVLocation")) / "NewData";
      } else {
        // This newdata needs to be lowercase when copying an RPG Maker MZ example project
        examplePath = std::filesystem::path(SettingsManager::instance().getValue<std::string>("rpgMakerMZLocation")) / "newdata";
      }
      // TODO: MZ corescripts selection

      examplePath.make_preferred();
      if (exists(examplePath)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(examplePath)) {
          const auto tmpPath = entry.path().generic_string().substr(examplePath.generic_string().size() + 1);
          const auto destPath = projectPath / std::filesystem::path(tmpPath);
          if (entry.is_directory() && !exists(destPath)) {
            create_directories(destPath);
          } else if (entry.is_regular_file()) {
            std::cout << destPath.generic_string() << std::endl;
            std::filesystem::copy_file(entry.path(), destPath);
          }
        }
      }
    }

    // The example's System.json and package.json have its own title, the new project gets the one that was entered
    if (!gameTitle.empty()) {
      const auto setTitle = [](const std::filesystem::path& path, const auto& apply) {
        if (!exists(path)) {
          return;
        }
        nlohmann::ordered_json json;
        if (std::ifstream file(path); file.good()) {
          json = nlohmann::ordered_json::parse(file, nullptr, false);
        }
        if (json.is_object()) {
          apply(json);
          if (std::ofstream file(path); file.good()) {
            file << json.dump(4);
          }
        }
      };
      setTitle(projectPath / "data/System.json", [&gameTitle](nlohmann::ordered_json& system) { system["gameTitle"] = gameTitle; });
      setTitle(projectPath / "package.json", [&gameTitle](nlohmann::ordered_json& package) {
        package["name"] = packageNameFromTitle(gameTitle);
        if (package.contains("window") && package["window"].is_object()) {
          package["window"]["title"] = gameTitle;
        }
      });
    }

    load(projectFilePath.generic_string(), projectPath.generic_string());
  }
}

#if 0
void MainWindow::drawTileInfo(MapRenderer::MapLayer& mapLayer, int z) {
  static constexpr std::array LayerNames{"A1"sv, "A2"sv, "A3"sv, "A4"sv, "A5"sv, "B"sv, "C"sv, "D"sv, "E"sv};
  for (const auto& layer : mapLayer.tileLayers) {
    for (const auto& tile : layer.rects) {
      if ((tile.x >= m_mapEditor.tileAbsoluteX() && tile.x < m_mapEditor.tileAbsoluteX() + m_mapEditor.tileSize()) &&
          (tile.y >= m_mapEditor.tileAbsoluteY() && tile.y < m_mapEditor.tileAbsoluteY() + m_mapEditor.tileSize())) {
        float u0 = tile.u;
        float v0 = tile.v;
        float u1 = u0 + tile.tileWidth;
        float v1 = v0 + tile.tileHeight;

        u0 /= layer.tex.width();
        v0 /= layer.tex.height();
        u1 /= layer.tex.width();
        v1 /= layer.tex.height();
        ImGui::Image(layer.tex, {static_cast<float>(m_mapEditor.tileSize()), static_cast<float>(m_mapEditor.tileSize())}, ImVec2{u0, v0}, ImVec2{u1, v1});
        std::string info = trFormat("Sheet: {} ({}), ID: {}, x: {}, y: {}, z: {},  width: {}, height: {}, u: {}, v: {}", m_mapEditor.tilemapView().tileset()->tilesetName(tile.tileSheet),
                                    LayerNames[tile.tileSheet], tile.tileId, tile.x, tile.y, z, tile.tileWidth, tile.tileHeight, tile.u, tile.v);
        if (TileHelper::isAutoTile(tile.tileId)) {
          info += trFormat(
              "\n"
              "AutoTile Shape: {}, Kind: {}\n"
              "WaterTile: {}, WaterfallTile: {}, GroundTile {}, RoofTile: {}, ShadowingTile: {},\n"
              "WallSide: {}, WallTop: {}, FloorTypeAutoTile: {}, WallTypeAutoTile: {}\n",
              TileHelper::getAutoTileShape(tile.tileId), TileHelper::getAutoTileKind(tile.tileId), TileHelper::isWaterTile(tile.tileId), TileHelper::isWaterfallTile(tile.tileId),
              TileHelper::isGroundTile(tile.tileId), TileHelper::isRoofTile(tile.tileId), TileHelper::isShadowingTile(tile.tileId), TileHelper::isWallTopTile(tile.tileId),
              TileHelper::isWallSideTile(tile.tileId), TileHelper::isFloorTypeAutotile(tile.tileId), TileHelper::isWallTypeAutotile(tile.tileId));
        }
        ImGui::Text("%s", info.c_str());
      }
    }
  }
}
#endif

void MainWindow::drawTileDebugger() {
  if (!m_showTileDebug || !m_mapEditor.map()) {
    return;
  }

  if (ImGui::Begin(trNOOP("Tile Debug"), &m_showTileDebug)) {
    // TODO: Rewrite
    // if (ImGui::BeginTabBar("##tiledebugger")) {
    //   if (ImGui::BeginTabItem(trNOOP("Lower"))) {
    //     for (int z = 0; z < 6; ++z) {
    //       drawTileInfo(m_mapEditor.mapRenderer().m_lowerLayers[z], z);
    //     }
    //     ImGui::EndTabItem();
    //   }
    //   if (ImGui::BeginTabItem(trNOOP("Upper"))) {
    //     for (int z = 0; z < 6; ++z) {
    //       drawTileInfo(m_mapEditor.mapRenderer().m_upperLayers[z], z);
    //     }
    //     ImGui::EndTabItem();
    //   }
    //   ImGui::EndTabBar();
    // }
  }
  ImGui::End();
}

void MainWindow::handleOpenFile() {
  static constexpr SDL_DialogFileFilter filters{
      "RPG Maker Projects",
      "rpgproject;rmmzproject",
  };
  const auto lastDir = SettingsManager::instance().getValue<std::string>("lastDirectory");
  const std::string directory = lastDir.empty() ? std::filesystem::current_path().generic_string() : lastDir;
  SDL_ShowOpenFileDialog(
      [](void* userdata, const char* const* filelist, int filter) {
        if (!filelist || !*filelist || filter >= 1) {
          return;
        }
        auto* window = static_cast<MainWindow*>(userdata);
        const std::filesystem::path path{filelist[0]};
        SettingsManager::instance().setValue("lastDirectory", absolute(path).remove_filename().generic_string());
        std::scoped_lock lock(window->m_projectToOpenMutex);
        window->m_projectToOpen.emplace(absolute(path).generic_string(), SettingsManager::instance().getValue<std::string>("lastDirectory"));
      },
      this, App::APP->getWindow()->getNativeWindow(), &filters, 1, directory.c_str(), false);
}

void MainWindow::handleCreateNewProject() { m_createNewProject.setOpen(true); }

void MainWindow::handleUndo() { m_undoGroup.undo(); }

void MainWindow::handleRedo() { m_undoGroup.redo(); }

std::string MainWindow::mapUndoDocument(const int mapId) { return std::format("map:{}", mapId); }

void MainWindow::updateActiveUndoStack() {
  // The window with focus decides which history Undo and Redo act on: the map editor's map, or the database for the
  // database editor and the map list
  const ImGuiWindow* focused = ImGui::GetCurrentContext()->NavWindow;
  if (!focused || !focused->RootWindow) {
    return;
  }
  const ImGuiID root = focused->RootWindow->ID;
  if (root == ImHashStr("###databaseeditor") || root == ImHashStr("###maps")) {
    m_undoGroup.setActiveStack(DatabaseUndoDocument);
  } else if (root == ImHashStr("###mapeditor") && m_mapEditor.map()) {
    if (const MapInfo* info = currentMapInfo()) {
      m_undoGroup.setActiveStack(mapUndoDocument(info->id()));
    }
  }
}

UndoStack& MainWindow::databaseUndoStack() {
  auto& stack = m_undoGroup.stack(DatabaseUndoDocument);
  // Undoing back to where the project was saved leaves the database as it was saved
  stack.setCleanFunction([this] {
    if (m_database) {
      m_database->markSaved();
    }
  });
  return stack;
}

UndoStack& MainWindow::mapUndoStack(const int mapId) {
  auto& stack = m_undoGroup.stack(mapUndoDocument(mapId));
  stack.setCleanFunction([this, mapId] {
    if (!m_database) {
      return;
    }
    if (MapInfo* info = m_database->mapInfos->map(mapId); info && info->mapLoaded()) {
      info->map()->markSaved();
      onDatabaseModified();
    }
  });
  return stack;
}

static std::string drawSubMenuItems(int currentMenu, const std::vector<std::vector<std::pair<std::string, std::string>>>& menus) {
  if (currentMenu >= menus.size()) {
    return {};
  }

  std::string loadFilepath;

  for (const std::vector<std::pair<std::string, std::string>>& menu = menus[currentMenu]; const auto& [path, title] : menu) {
    ImGui::PushID(path.c_str());
    if (ImGui::MenuItem(title.c_str())) {
      loadFilepath = path;
    }
    ImGui::PopID();
    ImGui::SetItemTooltip("%s", path.c_str());
  }
  if (!loadFilepath.empty()) {
    return loadFilepath;
  }
  ++currentMenu;
  if (currentMenu >= menus.size() || menus[currentMenu].empty()) {
    return loadFilepath;
  }
  if (ImGui::BeginMenu(std::format("##mru_menu_{}", currentMenu).c_str())) {
    loadFilepath = drawSubMenuItems(currentMenu, menus);
    ImGui::EndMenu();
  }
  return loadFilepath;
}

static constexpr auto kMaxItemsPerMRUMenu = 10;

void MainWindow::drawMenu() {
  std::string loadFilepath;
  if (ImGui::BeginMainMenuBar()) {
    if (ImGui::BeginMenu(trNOOP("File"))) {
      if (ImGui::MenuItemEx(trNOOP("New Project..."), ICON_FA_FILE, "Ctrl+N")) {
        handleCreateNewProject();
      }
      if (ImGui::MenuItemEx(trNOOP("Open Project..."), ICON_FA_FOLDER, "Ctrl+O")) {
        handleOpenFile();
      }
      if (ImGui::MenuItemEx(trNOOP("Close Project..."), ICON_FA_FOLDER_CLOSED)) {
        requestClose();
      }
      if (ImGui::MenuItemEx(trNOOP("Save Project..."), ICON_FA_FLOPPY_DISK, "Ctrl+S")) {
        save();
      }
      ImGui::Separator();

      const auto mru = SettingsManager::instance().getValue<std::deque<std::pair<std::string, std::string>>>("mru");
      if (ImGui::BeginMenuEx(trNOOP("Recent Projects"), "", !mru.empty())) {
        if (ImGui::MenuItemNoCheck(tr("Clear").c_str(), nullptr, ICON_FA_DELETE_LEFT)) {
          SettingsManager::instance().setValue<std::deque<std::pair<std::string, std::string>>>("mru", {});
        }
        if (!mru.empty()) {
          ImGui::Separator();
        }
        std::vector<std::vector<std::pair<std::string, std::string>>> menus;
        menus.emplace_back();
        for (int currentMenu = 0; const auto& s : mru) {
          if (menus[currentMenu].size() >= kMaxItemsPerMRUMenu) {
            menus.emplace_back();
            ++currentMenu;
          }
          menus[currentMenu].emplace_back(s);
        }
        loadFilepath = drawSubMenuItems(0, menus);
        ImGui::EndMenu();
      }
      ImGui::Separator();
      // TL-NOTE: Use ellipses character appropriate for your language
      // Deployment is referring to preparing a game for distribution to end users, exporting all related assets into an easily distributable form
      if (ImGui::MenuItemEx(trNOOP("Deployment..."), ICON_FA_BOXES_PACKING " ")) {
        // TODO: Implement game deployment
      }
      /*
      if (ImGui::MenuItem("Steam Management")) {
        // TODO: Debate on implementing this, it may not be wise, or worthwhile
      }
      */
      ImGui::Separator();
      // We're using std::format here instead of trFORMAT because we don't want to risk someone localizing the icon after the text
      if (ImGui::MenuItemEx(trNOOP("Exit"), ICON_FA_DOOR_CLOSED, "Ctrl+Q")) {
        App::APP->stop();
      }
      ImGui::EndMenu();
    }

    /* TODO: Implement shortcut handling, ImGui doesn't handle that for various reasons
     * so we have to do that ourselves
     */
    if (ImGui::BeginMenu(trNOOP("Edit"))) {
      const std::string undoText = m_undoGroup.undoText();
      if (ImGui::MenuItem(undoText.empty() ? trNOOP("Undo") : trFormat("Undo {}", undoText).c_str(), "Ctrl+Z", false, m_undoGroup.canUndo())) {
        handleUndo();
      }
      const std::string redoText = m_undoGroup.redoText();
      if (ImGui::MenuItem(redoText.empty() ? trNOOP("Redo") : trFormat("Redo {}", redoText).c_str(), "Ctrl+Shift+Z", false, m_undoGroup.canRedo())) {
        handleRedo();
      }
      ImGui::Separator();
      if (ImGui::MenuItem(trNOOP("Cut"), "Ctrl+X")) {
        // TODO: Implement clipboard
      }
      if (ImGui::MenuItem(trNOOP("Copy"), "Ctrl+C")) {
        // TODO: Implement clipboard
      }
      if (ImGui::MenuItem(trNOOP("Paste"), "Ctrl+V")) {
        // TODO: Implement clipboard
      }
      if (ImGui::MenuItem(trNOOP("Delete"), "Del")) {
        // TODO: Implement
      }
      ImGui::Separator();
      if (ImGui::MenuItem(trNOOP("Find"), "Ctrl+F")) {
        // TODO: Implement
      }
      if (ImGui::MenuItem(trNOOP("Find Next"), "F3")) {
        // TODO: Implement
      }
      if (ImGui::MenuItem(trNOOP("Find Previous"), "Shift+F3")) {
        // TODO: Implement
      }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(trNOOP("Mode"))) {
      if (ImGui::MenuItem(trNOOP("Map"), "F5", editMode() == EditMode::Map)) {
        enterMapEditMode();
      }
      if (ImGui::MenuItem(trNOOP("Event"), "F6", editMode() == EditMode::Event)) {
        enterEventEditMode();
      }
      ImGui::Separator();
      if (ImGui::MenuItem(trNOOP("Game Preview"), "F7", !m_mapEditor.prisonMode())) {
        m_mapEditor.togglePrisonMode();
      }
      if (ImGui::IsItemHovered()) {
        // TL-NOTE: Refers to Game Preview mode and is in reference to how events are drawn to the screen.
        // Displays as a tooltip.
        ImGui::SetTooltip("%s", trNOOP("Toggles event borders, layer render order, and animations."));
      }
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(trNOOP("Draw"))) {
      for (const auto& tool : MapToolsManager::instance().tools()) {
        if (!tool) {
          continue;
        }

        if (const auto icon = tool->icon()) {
          ImGui::Image(icon, {static_cast<float>(icon.width()), static_cast<float>(icon.height())});
          ImGui::SameLine();
        }
        const auto fontIcon = tool->fontIcon();
        if (ImGui::MenuItemEx(tool->name().c_str(), fontIcon.empty() ? nullptr : fontIcon.c_str(), nullptr, MapToolsManager::instance().currentTool() == tool, editMode() == EditMode::Map)) {
          MapToolsManager::instance().setCurrentTool(tool->identifier());
        }
        if (!tool->description().empty()) {
          ImGui::SetItemTooltip("%s", tool->description().c_str());
        }
      }
      // for (auto v : magic_enum::enum_values<DrawTool>()) {
      //   if (ImGui::MenuItem(DecodeEnumName(magic_enum::enum_name(v)).data(), nullptr, drawTool() == v, editMode() == EditMode::Map)) {
      //     setDrawTool(v);
      //   }
      // }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(trNOOP("Scale"))) {
      if (ImGui::MenuItem(trNOOP("Zoom In"), "Ctrl++", false, m_mapEditor.zoom() > 0.25f)) {
        m_mapEditor.scale(0.25f);
      }
      if (ImGui::MenuItem(trNOOP("Zoom Out"), "Ctrl+-", false, m_mapEditor.zoom() < 4.f)) {
        m_mapEditor.scale(-0.25f);
      }
      if (ImGui::MenuItem(trNOOP("Actual Size"), "Ctrl+0", false, m_mapEditor.zoom() != 1.f)) {
        m_mapEditor.setScale(1.f);
      }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(trNOOP("View"))) {
      if (ImGui::BeginMenu(trNOOP("Toolbars"))) {
        m_toolBars.drawToolBarsMenu();
        ImGui::EndMenu();
      }
      if (bool visible = m_statusBar.isVisible(); ImGui::MenuItem(trNOOP("Status Bar"), nullptr, &visible)) {
        m_statusBar.setVisible(visible);
      }
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(trNOOP("Tools"))) {
      if (ImGui::MenuItem(trNOOP("Settings"), "F8")) {
        m_settingsDialog.setOpen(true);
      }
      if (ImGui::MenuItem(trNOOP("Database"), "F9", false, m_databaseEditor != std::nullopt && m_databaseEditor->isReady())) {
        m_databaseEditor->open();
      }
      if (ImGui::MenuItem(trNOOP("NWJS Version Manager"), "F10")) {
        NWJSVersionManager::instance().open();
      }
      if (ImGui::MenuItem(trNOOP("Event Searcher..."), "F11", false, m_databaseEditor != std::nullopt && m_databaseEditor->isReady())) {
        m_eventSearcher.open();
      }
#if !ORE_DISABLE_SCRIPTING
      if (ImGui::MenuItem(trNOOP("Plugin Manager..."), "F12")) {
        m_pluginManagerDialog.setOpen(true);
      }
      if (ImGui::MenuItem(trNOOP("Plugin Log..."))) {
        m_pluginLogDialog.setOpen(true);
      }
      if (EditorPluginManager::developerMode() && ImGui::MenuItem(trNOOP("Debugger..."))) {
        m_scriptDebuggerDialog.setOpen(true);
      }
#endif

      if (ImGui::MenuItem(trNOOP("Edit Package Info"), nullptr, false, m_database != std::nullopt && !m_jsonInspector.isOpen())) {
        m_jsonInspector.openFile(m_database->basePath / "package.json");
        m_jsonInspector.setOpen();
      }
      ORE_DISABLE_EXPERIMENTAL_BEGIN();
      if (ImGui::MenuItem(trNOOP("LibLCF..."), "", false, m_databaseEditor != std::nullopt && m_databaseEditor->isReady())) {
        m_libLCF->open();
      }
      ORE_DISABLE_EXPERIMENTAL_END();

      ORE_DISABLE_EXPERIMENTAL_BEGIN();
      if (ImGui::MenuItem(trNOOP("Translator"), nullptr, false, DatabaseEditor::instance() && DatabaseEditor::instance()->isReady())) {
        m_translator.setOpen(true);
      }
      ORE_DISABLE_EXPERIMENTAL_END();

      /* Add tools above this */
      ImGui::Separator();
      if (ImGui::MenuItem(trNOOP("Reset Window Layout"))) {
        ImGui::ClearIniSettings();
      }
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(trNOOP("Game"))) {
      if (ImGui::MenuItem(trNOOP("Play Test"), "Ctrl+R", false, canPlayTest())) {
        startPlayTest();
      }
#if ORE_GAME_DEBUGGER
      if (ImGui::MenuItem(trNOOP("Game Debugger"), nullptr, m_gameDebugger && m_gameDebuggerOpen)) {
        if (m_gameDebugger && m_gameDebuggerOpen) {
          m_gameDebuggerOpen = false;
        } else {
          openGameDebugger(m_playTestPort);
        }
      }
      ImGui::SetItemTooltip("%s", trNOOP("Shows and edits the running play-test: switches, variables, the map, the game state and its console."));
      bool openOnPlayTest = SettingsManager::instance().getValue("openGameDebuggerOnPlayTest", true);
      if (ImGui::MenuItem(trNOOP("Open Game Debugger on Play Test"), nullptr, &openOnPlayTest)) {
        SettingsManager::instance().setValue("openGameDebuggerOnPlayTest", openOnPlayTest);
      }
#endif
      ImGui::Separator();
      if (ImGui::MenuItem(trNOOP("Open Folder"), nullptr, false, DatabaseEditor::instance() && DatabaseEditor::instance()->isReady())) {
        SDL_OpenURL(std::format("file://{}", m_database->basePath.generic_string()).c_str());
      }

      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
      if (ImGui::MenuItem("Contents", "F1")) {}
      if (ImGui::MenuItem("Tutorials...")) {}
      ImGui::Separator();
      if (ImGui::MenuItem(trNOOP("About"))) {
        m_aboutDialog.setOpen(true);
      }
      ORE_CHECK_DEBUG_BEGIN()
      if (ImGui::MenuItem("Show Tile Debugger", nullptr, &m_showTileDebug)) {}
      if (ImGui::MenuItem("Show Demo", nullptr, &m_showDemoWindow)) {}
      ORE_CHECK_DEBUG_END()
      ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
  }

  if (!loadFilepath.empty()) {
    openProject(loadFilepath, std::filesystem::absolute(loadFilepath).remove_filename().generic_string());
  }
  handleKeyboardShortcuts();
}

void MainWindow::handleKeyboardShortcuts() {
  /* File Menu */
  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_N)) {
    // TODO: implement new project creation
  }

  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_O)) {
    handleOpenFile();
  }

  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_S)) {
    // TODO: implement saving
  }

  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_Q)) {
    App::APP->stop();
  }

  /* Edit Menu */
  // A text field being edited has its own undo, and a modal dialog edits something that isn't in the history yet
  const bool undoAllowed = !ImGui::GetIO().WantTextInput && !ImGui::GetTopMostPopupModal();
  if (undoAllowed && (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && !(ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) &&
      ImGui::IsKeyPressed(ImGuiKey_Z)) {
    handleUndo();
  }
  if (undoAllowed && (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) &&
      ImGui::IsKeyPressed(ImGuiKey_Z)) {
    handleRedo();
  }
  /* TODO Clipboard */
  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_X)) {
    // TODO: Implement clipboard cut
  }

  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_C)) {
    // TODO: Implement clipboard copy
  }

  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_V)) {
    // TODO: Implement clipboard paste
  }

  if (ImGui::IsKeyReleased(ImGuiKey_Delete)) {
    // TODO: Implement Delete
  }

  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && ImGui::IsKeyPressed(ImGuiKey_F)) {
    // TODO: Implement Find
  }
  if (ImGui::IsKeyPressed(ImGuiKey_F3)) {
    // TODO: Implement Find Next
  }

  if ((ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) && ImGui::IsKeyPressed(ImGuiKey_F3)) {
    // TODO: Implement Find Previous
  }

  /* Mode */
  if (ImGui::IsKeyPressed(ImGuiKey_F5)) {
    enterMapEditMode();
  }

  if (ImGui::IsKeyPressed(ImGuiKey_F6)) {
    enterEventEditMode();
  }
  if (ImGui::IsKeyPressed(ImGuiKey_F7)) {
    m_mapEditor.togglePrisonMode();
  }

  /* Scale */
  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd))) {
    m_mapEditor.scale(0.25f);
  }
  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract))) {
    m_mapEditor.scale(-0.25f);
  }
  if ((ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl)) && (ImGui::IsKeyPressed(ImGuiKey_Keypad0) || ImGui::IsKeyPressed(ImGuiKey_0))) {
    m_mapEditor.setScale(1.f);
  }

  /* Tools */
  if (ImGui::IsKeyReleased(ImGuiKey_F8)) {
    m_settingsDialog.setOpen(true);
  }
  if (ImGui::IsKeyReleased(ImGuiKey_F9)) {
    m_databaseEditor->open();
  }
  ORE_CHECK_EXPERIMENTAL_BEGIN()
  if (ImGui::IsKeyReleased(ImGuiKey_F10)) {
    NWJSVersionManager::instance().open();
  }
  ORE_CHECK_EXPERIMENTAL_END();
  if (ImGui::IsKeyReleased(ImGuiKey_F11)) {
    m_eventSearcher.open();
  }
#if !ORE_DISABLE_SCRIPTING
  if (ImGui::IsKeyReleased(ImGuiKey_F12)) {
    m_pluginManagerDialog.setOpen(true);
  }
#endif

  // TODO: Add missing tools
  /* Game */
  if ((ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) && ImGui::IsKeyPressed(ImGuiKey_R)) {
    // TODO: Implement Play Test
  }

  /* Help */
  if (ImGui::IsKeyPressed(ImGuiKey_F1)) {
    // TODO: Help
  }
}

void MainWindow::setMap(MapInfo& in) {
  if (currentMapInfo()) {
    currentMapInfo()->closeIfNotModified();
  }

  if (in.id() == 0) {
    m_mapListView.setCurrentMapId(0);
    m_mapEditor.setMap(nullptr);
    m_mapProperties.setMapInfo(nullptr);
    return;
  }

  m_mapListView.setCurrentMapId(in.id(), true);
  if (m_mapListView.currentMapInfo()) {
    m_mapEditor.setMap(&in);
    m_database->mapInfos->setCurrentMap(&in);
    m_mapProperties.setMapInfo(&in);
  } else {
    m_mapEditor.setMap(nullptr);
    m_database->mapInfos->setCurrentMap(nullptr);
    m_mapProperties.setMapInfo(nullptr);
  }

  m_database->system->setEditMapId(in.id());
  // Undo follows the map that's open, unless the database's history is the one in use
  if (m_undoGroup.activeDocument() != DatabaseUndoDocument) {
    m_undoGroup.setActiveStack(mapUndoDocument(in.id()));
  }

  SDL_SetCursor(SDL_GetDefaultCursor());
}

void MainWindow::onDatabaseReady() {
  Translator::instance().initialize();
  MapInfo* info = m_database->mapInfos->map(0);
  SettingsManager::instance().setValue("lastProject", m_database->projectFilePath.generic_string());
  info->setExpanded(true);
  info->setName(m_database->system->gameTitle().empty() ? std::filesystem::path(m_database->projectFilePath).filename().generic_string() : m_database->system->gameTitle());
  APP_INFO("Loaded project!");
  // Load the previously loaded map
  m_mapEditor.clearLayers();
  m_mapListView.setMapInfos(&m_database->mapInfos.value());

  if (MapInfo* m = m_database->mapInfos->map(m_database->system->editMapId()); m != nullptr) {
    setMap(*m);
  }

  auto mru = SettingsManager::instance().getValue<std::deque<std::pair<std::string, std::string>>>("mru");
  if (const auto fileIt = std::ranges::find_if(mru, [this](const auto& t) { return t.first == m_database->projectFilePath; }); fileIt == mru.end()) {
    mru.emplace_front(m_database->projectFilePath.generic_string(),
                      m_database->system->gameTitle().empty() ? std::filesystem::path(m_database->projectFilePath).filename().generic_string() : m_database->system->gameTitle());
  } else {
    mru.erase(fileIt);
    mru.emplace_front(m_database->projectFilePath.generic_string(),
                      m_database->system->gameTitle().empty() ? std::filesystem::path(m_database->projectFilePath).filename().generic_string() : m_database->system->gameTitle());
  }
  while (mru.size() > SettingsManager::instance().getValue("maxMru", 10)) {
    mru.pop_back();
  }

  SettingsManager::instance().setValue("mru", mru);
  m_isLoaded = true;
  /* Disconnect the signal so we don't get spammed */
  m_databaseEditor->onReady.disconnect<&MainWindow::onDatabaseReady>(this);

  const auto gameTitle =
      Database::instance()->system->gameTitle().empty() ? std::filesystem::path(m_database->projectFilePath).filename().replace_extension().generic_string() : m_database->system->gameTitle();
  App::APP->getWindow()->setTitle(std::format("{} - [{}]", kApplicationTitle, gameTitle));
#if !ORE_DISABLE_SCRIPTING
  EditorPluginManager::instance().projectOpened();
#endif
}

void MainWindow::onDatabaseModified() {
  // This fires for every edit, so the title is only worked out once per frame in draw()
  m_titleNeedsUpdate = true;
}

void MainWindow::updateTitle() {
  m_titleNeedsUpdate = false;
  const auto gameTitle =
      Database::instance()->system->gameTitle().empty() ? std::filesystem::path(m_database->projectFilePath).filename().replace_extension().generic_string() : m_database->system->gameTitle();
  // Saving and editing objects outside the database fire too, so the title follows what's actually unsaved
  const auto title = std::format("{} - [{}{}]", kApplicationTitle, gameTitle, m_database->isModified() ? "*" : "");
  if (title != App::APP->getWindow()->getTitle()) {
    App::APP->getWindow()->setTitle(title);
  }
}
// TODO: Rewrite toolbar plugin interface
void MainWindow::addToolbarButton(const std::string& id, ToolbarCategory category, asIScriptFunction* func) {
  auto button = m_toolbarButtons.emplace_back(std::make_shared<ToolbarButton>(id, category, func));
  if (auto* toolBar = m_toolBars.toolBar(toolBarId(category))) {
    toolBar->addAction({.id = "plugin:" + id, .text = id, .triggered = [button] { button->callOnClicked(); }, .visible = experimentalFeaturesEnabled});
  }
}

void MainWindow::loadTransientSettings() {
  if (m_transientSettingsLoaded) {
    return;
  }
  /* Restore the user's stored session */
  const auto state = TransientSettingsManager::instance().getValue<std::string>("imguiState");
  if (!state.empty()) {
    ImGui::ClearIniSettings();
    ImGui::LoadIniSettingsFromMemory(state.c_str(), state.length());
  }
  m_transientSettingsLoaded = true;
}

void AddToolbarButton(asIScriptGeneric* generic) {
  const std::string name = *static_cast<std::string*>(generic->GetArgAddress(0));
  const auto category = static_cast<ToolbarCategory>(generic->GetArgDWord(1));
  const auto func = static_cast<asIScriptFunction*>(generic->GetArgAddress(2));
  MainWindow::instance()->addToolbarButton(name, category, func);
}

void AddCallback(asIScriptFunction* func) {
  //
}

template <typename E>
constexpr void RegisterEnum() {
  static_assert(std::is_enum_v<E>, "E must be an enum");
  const auto engine = ScriptEngine::instance().engine();

  const auto enumName = magic_enum::enum_type_name<E>();
  engine->RegisterEnum(enumName.data());

  for (const auto& v : magic_enum::enum_values<E>()) {
    int r = engine->RegisterEnumValue(enumName.data(), magic_enum::enum_name(v).data(), static_cast<int>(v));
    assert(r >= 0);
  }
}

void MainWindow::RegisterBindings() {
  auto engine = ScriptEngine::instance().engine();
  engine->RegisterEnum("ToolbarCategory");
  RegisterEnum<ToolbarCategory>();

  int r = engine->RegisterFuncdef("void ToolBarButtonClicked()");
  assert(r >= 0);
  r = engine->RegisterGlobalFunction("void addToolbarButton(const string& in, ToolbarCategory category, ToolBarButtonClicked @const cb)", asFUNCTION(AddToolbarButton), asCALL_GENERIC);
  assert(r >= 0);
}

bool MainWindow::canPlayTest() const {
  return NWJSVersionManager::instance().nwjsForCurrentPlatformAvailable() && DatabaseEditor::instance() && DatabaseEditor::instance()->isReady() && !m_playTestProcess;
}

void MainWindow::startPlayTest() {
  const auto& basePath = Database::instance()->basePath;
  std::uint16_t port = 9222;
#if ORE_GAME_DEBUGGER
  // NW.js lets a port in package.json's "chromium-args" override the command line, so attach to that one.
  if (const auto projectPort = DebuggerApp::projectDebugPort(basePath)) {
    port = *projectPort;
  }
  m_playTestPort = port;
#endif
  m_playTestProcess.emplace(Process(NWJSVersionManager::instance().nwjsPathForCurrentPlatform(), {std::format("--remote-debugging-port={}", port), basePath.generic_string(), "test"}));
#if ORE_GAME_DEBUGGER
  if (SettingsManager::instance().getValue("openGameDebuggerOnPlayTest", true)) {
    openGameDebugger(port);
  }
#endif
}

#if ORE_GAME_DEBUGGER
void MainWindow::openGameDebugger(const std::uint16_t port) {
  const DebuggerApp::Fonts fonts{App::APP->getMainFont(), App::APP->getMonoFont()};
  if (!m_gameDebugger) {
    m_gameDebugger = std::make_unique<DebuggerApp>(DebuggerApp::Options{.debugPort = port, .hosted = true}, fonts);
  } else if (m_gameDebugger->port() != port || m_playTestProcess) {
    m_gameDebugger->attachTo(port); // A new play-test: start over on its port
  }
  m_gameDebuggerOpen = true;
}

void MainWindow::drawGameDebugger() {
  if (!m_gameDebugger) {
    return;
  }
  if (!m_gameDebuggerOpen) {
    m_gameDebugger.reset(); // Closed: detach from the game
    return;
  }
  m_gameDebugger->setFonts({App::APP->getMainFont(), App::APP->getMonoFont()});
  m_gameDebugger->update();
  if (!m_gameDebugger->draw(&m_gameDebuggerOpen)) {
    m_gameDebugger.reset();
  }
}
#endif
