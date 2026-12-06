#pragma once

// ORE Game Debugger: an ImGui front end over GameInspector that shows and edits
// a running RPG Maker MV/MZ test play. Runs standalone (debugger/main.cpp) or
// hosted in Open RPG Editor as a window of its own (Options::hosted).

#include "Editor/ImGuiExt/DockLayout.hpp"
#include "GameInspector.hpp"

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

struct ImFont;

class DebuggerApp {
public:
  struct Options {
    std::uint16_t debugPort = 9222;
    bool autoAttach = true;
    // Paths whose tree nodes start open (e.g. "$gameParty"), mainly for screenshots.
    std::vector< std::string > expandPaths;
    std::optional< int > selectEventId;
    // Windows to bring to front at startup: overview, state, map, switches,
    // variables, console, eventlog.
    std::vector< std::string > focusWindows;
    // Map zoom at start: 0 fits the map to the panel, otherwise 1 = 100% (48 px tiles).
    float mapZoom = 0.f;
    bool followPlayer = false; // Keep the player centred when zoomed in
    // Inside Open RPG Editor: one window of its own (a separate OS window) that
    // hosts the panels, instead of taking over the whole viewport.
    bool hosted = false;
  };

  struct Fonts {
    ImFont* ui = nullptr;
    ImFont* mono = nullptr;
  };

  DebuggerApp(Options options, Fonts fonts);
  ~DebuggerApp();
  DebuggerApp(const DebuggerApp&) = delete;
  DebuggerApp& operator=(const DebuggerApp&) = delete;

  void update(); // Once per frame (before or during the ImGui frame)
  // Inside the ImGui frame. Hosted: draws the debugger window, `open` is its
  // close button; returns false once it was closed.
  bool draw(bool* open = nullptr);

  // The host may rebuild its fonts (DPI or font settings changes).
  void setFonts(const Fonts& fonts) { m_fonts = fonts; }

  // Starts over for a new play-test on `port`, keeping the console and log.
  void attachTo(std::uint16_t port);
  [[nodiscard]] std::uint16_t port() const { return m_options.debugPort; }

  // The DevTools port a project forces through package.json's "chromium-args"
  // (--remote-debugging-port=N). NW.js lets it override the command line, so a
  // play-test must be attached on this port when it is set.
  static std::optional< std::uint16_t > projectDebugPort(const std::filesystem::path& projectDir);

  // Everything needed for a representative screenshot has arrived.
  [[nodiscard]] bool hasAllData() const;

private:
  using Clock = std::chrono::steady_clock;

  struct ConsoleLine {
    double time;
    std::string level;
    std::string text;
  };
  struct LogEntry {
    double time;
    std::string event;
    std::string text;
  };
  struct MapEvent {
    int id = 0;
    std::string name;
    int x = 0, y = 0;
    float rx = 0, ry = 0;
    int direction = 2;
    int page = -1;
    std::string image;
    bool erased = false;
    bool running = false;
  };
  struct MapState {
    bool valid = false;
    int mapId = 0;
    std::string name;
    std::string displayName;
    int width = 0, height = 0;
    float playerX = 0, playerY = 0;
    int playerDirection = 2;
    bool interpreterRunning = false;
    int interpreterEventId = 0;
    int interpreterIndex = 0;
    std::vector< MapEvent > events;
  };

  // Connection and polling
  void attach();
  void onReady();
  void requestState();
  void requestMap();
  void requestPassability(int mapId);
  void requestDump();
  void requestSelection();
  void loadSwitchesAndVariables();
  double now() const;

  // Panels
  void drawToolbar();
  void drawOverview();
  void drawStateTree();
  void drawJsonNode(const std::string& label, const nlohmann::json& value, const std::string& path, bool editable);
  void drawLeafValue(const nlohmann::json& value, const std::string& path, bool editable);
  void drawSwitches();
  void drawVariables();
  void drawMap();
  void drawSelection();
  void drawConsole();
  void drawEventLog();
  void selectRequestedTabs();
  static float uiScale();
  void setupDockLayout();
  bool beginPanel(const char* title, const char* id);
  static std::string panelId(const std::string& id);
  void drawMapToolbar(float fitTile);
  void setMapZoom(float tile, float fitTile, std::optional< ImVec2 > anchor);

  static std::string childPath(const std::string& parent, const std::string& key);
  static std::string childPath(const std::string& parent, std::size_t index);
  static std::string valueText(const nlohmann::json& value);

  Options m_options;
  Fonts m_fonts;
  ws::GameInspector m_inspector;
  Clock::time_point m_started = Clock::now();
  std::string m_status = "Not attached";

  // Game data
  nlohmann::json m_state;               // "state" request
  nlohmann::json m_dump;                // "dump" request
  double m_dumpTime = 0;
  bool m_dumpPending = false;
  bool m_autoDump = false;
  float m_autoDumpInterval = 2.0f;
  double m_lastDumpRequest = -1;
  std::vector< std::string > m_switchNames, m_variableNames;
  nlohmann::json m_switchValues = nlohmann::json::array();
  nlohmann::json m_variableValues = nlohmann::json::array();
  std::vector< double > m_switchChanged, m_variableChanged; // time of last change per id
  MapState m_map;
  int m_passabilityMapId = -1;
  std::string m_passability; // '.' passable, '#' blocked, per tile, row-major
  int m_selectedEvent = 0;
  nlohmann::json m_selection;
  bool m_namesLoaded = false;
  bool m_valuesLoaded = false;

  double m_lastState = -1, m_lastMap = -1, m_lastSelection = -1, m_lastValues = -1;
  bool m_statePending = false, m_mapPending = false, m_selectionPending = false;

  std::deque< ConsoleLine > m_console;
  std::deque< LogEntry > m_log;
  std::string m_treeFilter, m_switchFilter, m_variableFilter;
  bool m_consoleAutoScroll = true;
  std::size_t m_consoleLinesSeen = 0;
  float m_consoleLastMaxY = 0;
  ImGui::DockLayout m_dockLayout{"ore_game_debugger_dockspace", 1};
  int m_frame = 0;
  double m_lastAttachAttempt = -10;
  bool m_bringToFront = false;
  ImGuiWindowClass m_panelClass;

  // Map view: m_mapTile == 0 fits the map to the panel, otherwise the tile size
  // in pixels at 100% UI scale. A zoom keeps the tile under the cursor (or the
  // view's centre) in place: m_mapAnchor* are applied on the next frame.
  float m_mapTile = 0.f;
  bool m_mapFollowPlayer = false;
  std::optional< ImVec2 > m_mapAnchorTile;   // map position (tiles)...
  ImVec2 m_mapAnchorView{};                  // ...that goes here in the view
  ImVec2 m_mapViewSize{}, m_mapViewScroll{}, m_mapViewPad{};
  std::set< std::string > m_expandPaths;
  std::map< std::string, double > m_numberEdits; // Numbers being typed, by path

};
