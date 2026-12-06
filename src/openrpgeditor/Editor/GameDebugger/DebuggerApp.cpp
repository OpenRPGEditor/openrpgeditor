#include "DebuggerApp.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <IconsFontAwesome6.h>
#include "OreInspectorScript.hpp"

#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <regex>

namespace {

// --- Safe JSON access (everything here comes from the game) -----------------
double num(const nlohmann::json& j, const char* key, const double fallback = 0) {
  if (!j.is_object()) {
    return fallback;
  }
  const auto it = j.find(key);
  return it != j.end() && it->is_number() ? it->get< double >() : fallback;
}
std::string str(const nlohmann::json& j, const char* key, const std::string& fallback = {}) {
  if (!j.is_object()) {
    return fallback;
  }
  const auto it = j.find(key);
  return it != j.end() && it->is_string() ? it->get< std::string >() : fallback;
}
bool boolean(const nlohmann::json& j, const char* key, const bool fallback = false) {
  if (!j.is_object()) {
    return fallback;
  }
  const auto it = j.find(key);
  return it != j.end() && it->is_boolean() ? it->get< bool >() : fallback;
}

bool containsIgnoreCase(const std::string& haystack, const std::string& needle) {
  if (needle.empty()) {
    return true;
  }
  return std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(), [](const char a, const char b) {
           return std::tolower(static_cast< unsigned char >(a)) == std::tolower(static_cast< unsigned char >(b));
         }) != haystack.end();
}

// Special values produced by ore_inspector.js snapshots.
bool isSpecial(const nlohmann::json& v) { return v.is_object() && (v.contains("__type") || v.contains("__ref")); }

constexpr ImVec4 kColorString{0.80f, 0.86f, 0.55f, 1.f};
constexpr ImVec4 kColorNumber{0.55f, 0.78f, 1.00f, 1.f};
constexpr ImVec4 kColorBool{0.95f, 0.65f, 0.40f, 1.f};
constexpr ImVec4 kColorMuted{0.55f, 0.57f, 0.62f, 1.f};
constexpr ImVec4 kColorClass{0.75f, 0.62f, 0.95f, 1.f};
constexpr ImVec4 kColorOk{0.40f, 0.85f, 0.50f, 1.f};
constexpr ImVec4 kColorWarn{0.95f, 0.80f, 0.35f, 1.f};
constexpr ImVec4 kColorError{0.95f, 0.42f, 0.42f, 1.f};

// Compact live view of the map for the map panel (one call, ~every 200 ms).
constexpr const char* kMapScript = R"JS((function () {
  if (typeof $gameMap === "undefined" || !$gameMap || !$dataMap || !$gameMap.mapId()) return null;
  var interp = $gameMap._interpreter;
  var events = $gameMap.events().map(function (e) {
    var data = e.event();
    return {
      id: e.eventId(), name: data ? data.name : "", x: e.x, y: e.y, rx: e._realX, ry: e._realY,
      dir: e.direction(), page: e._pageIndex, image: e.characterName(), erased: !!e._erased,
      running: !!(e._interpreter && e._interpreter.isRunning()) || (interp.isRunning() && interp.eventId() === e.eventId())
    };
  });
  var info = typeof $dataMapInfos !== "undefined" && $dataMapInfos ? $dataMapInfos[$gameMap.mapId()] : null;
  return {
    mapId: $gameMap.mapId(), name: info ? info.name : "", displayName: $gameMap.displayName(),
    width: $gameMap.width(), height: $gameMap.height(),
    player: { x: $gamePlayer._realX, y: $gamePlayer._realY, dir: $gamePlayer.direction() },
    interpreter: { running: interp.isRunning(), eventId: interp.eventId(), index: interp._index },
    events: events
  };
})())JS";

// Passability of every tile ('.' passable in some direction, '#' blocked); once per map.
constexpr const char* kPassabilityScript = R"JS((function () {
  if (typeof $gameMap === "undefined" || !$gameMap || !$dataMap) return null;
  var w = $gameMap.width(), h = $gameMap.height(), tiles = "";
  for (var y = 0; y < h; y++) for (var x = 0; x < w; x++) {
    var p = $gameMap.isPassable(x, y, 2) || $gameMap.isPassable(x, y, 4) || $gameMap.isPassable(x, y, 6) || $gameMap.isPassable(x, y, 8);
    tiles += p ? "." : "#";
  }
  return { mapId: $gameMap.mapId(), tiles: tiles };
})())JS";

std::string formatPlaytime(const double seconds) {
  const auto s = static_cast< long long >(seconds);
  return std::format("{:d}:{:02d}:{:02d}", s / 3600, (s / 60) % 60, s % 60);
}

} // namespace

DebuggerApp::DebuggerApp(Options options, Fonts fonts)
: m_options(std::move(options))
, m_fonts(fonts) {
  for (const auto& path : m_options.expandPaths) {
    m_expandPaths.insert(path);
  }
  if (m_options.selectEventId) {
    m_selectedEvent = *m_options.selectEventId;
  }
  m_mapTile = std::max(0.f, m_options.mapZoom) * 48.f;
  setupDockLayout();
  m_mapFollowPlayer = m_options.followPlayer && m_mapTile > 0.f;

  m_inspector.setReadyHandler([this] { onReady(); });
  m_inspector.setDisconnectHandler([this](const std::string_view reason) {
    m_status = std::format("Disconnected: {}", reason);
    m_log.push_back({now(), "detached", std::string(reason)});
  });
  m_inspector.setConsoleHandler([this](const std::string_view level, const std::string_view text) {
    // One entry per line: the list assumes every row is one line tall.
    std::string_view rest = text;
    while (true) {
      const auto newline = rest.find('\n');
      std::string line(rest.substr(0, newline));
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
        line.pop_back();
      }
      if (!line.empty()) {
        m_console.push_back({now(), std::string(level), std::move(line)});
      }
      if (newline == std::string_view::npos) {
        break;
      }
      rest.remove_prefix(newline + 1);
    }
    while (m_console.size() > 5000) {
      m_console.pop_front();
    }
  });
  m_inspector.setEventHandler([this](const std::string_view event, const nlohmann::json& params) {
    const double t = now();
    if (event == "switch") {
      const int id = static_cast< int >(num(params, "id", -1));
      if (id > 0 && params.contains("value")) {
        if (static_cast< int >(m_switchValues.size()) <= id) {
          m_switchValues.get_ref< nlohmann::json::array_t& >().resize(id + 1);
        }
        m_switchValues[id] = params["value"];
        if (static_cast< int >(m_switchChanged.size()) <= id) {
          m_switchChanged.resize(id + 1, -100);
        }
        m_switchChanged[id] = t;
      }
    } else if (event == "variable") {
      const int id = static_cast< int >(num(params, "id", -1));
      if (id > 0 && params.contains("value")) {
        if (static_cast< int >(m_variableValues.size()) <= id) {
          m_variableValues.get_ref< nlohmann::json::array_t& >().resize(id + 1);
        }
        m_variableValues[id] = params["value"];
        if (static_cast< int >(m_variableChanged.size()) <= id) {
          m_variableChanged.resize(id + 1, -100);
        }
        m_variableChanged[id] = t;
      }
    }
    m_log.push_back({t, std::string(event), params.dump()});
    while (m_log.size() > 2000) {
      m_log.pop_front();
    }
  });

  if (m_options.autoAttach) {
    attach();
  }
}

// Stop while every member the request handlers touch is still alive.
DebuggerApp::~DebuggerApp() { m_inspector.stop(); }

// --focus: once the docked windows exist, make each requested one the selected
// tab of its dock node. New windows grab focus as they are created, and the
// focused window's tab wins its node, so the requested windows are focused too
// (the last one named keeps keyboard focus).
void DebuggerApp::selectRequestedTabs() {
  for (const auto& window : m_options.focusWindows) {
    ImGuiWindow* found = ImGui::FindWindowByName(panelId(window).c_str());
    if (found && found->DockNode && found->DockNode->TabBar) {
      found->DockNode->TabBar->NextSelectedTabId = found->TabId;
      ImGui::FocusWindow(found); // The focused window's tab wins its node, so focus it too
    }
  }
}

// Sizes written in 100% units are multiplied by this: the style's DPI scale
// (standalone, see applyStyle in main.cpp) and, in ORE, the scale of the
// viewport the window is on (io.ConfigDpiScaleFonts).
float DebuggerApp::uiScale() {
  const float viewport = ImGui::GetIO().ConfigDpiScaleFonts ? ImGui::GetCurrentContext()->CurrentDpiScale : 1.f;
  return ImGui::GetStyle().FontScaleDpi * (viewport > 0.f ? viewport : 1.f);
}

double DebuggerApp::now() const { return std::chrono::duration< double >(Clock::now() - m_started).count(); }

std::optional< std::uint16_t > DebuggerApp::projectDebugPort(const std::filesystem::path& projectDir) {
  std::ifstream file(projectDir / "package.json");
  if (!file) {
    return std::nullopt;
  }
  const nlohmann::json package = nlohmann::json::parse(file, nullptr, false);
  const std::string args = str(package, "chromium-args");
  std::smatch match;
  if (static const std::regex pattern(R"(--remote-debugging-port[= ](\d+))"); std::regex_search(args, match, pattern)) {
    const int port = std::stoi(match[1].str());
    if (port > 0 && port < 65536) {
      return static_cast< std::uint16_t >(port);
    }
  }
  return std::nullopt;
}

void DebuggerApp::attachTo(const std::uint16_t port) {
  m_inspector.stop();
  m_options.debugPort = port;
  m_options.autoAttach = true;
  // Game data belongs to the previous session; the console and event log stay
  // (a crash's last messages are often what you want to read).
  m_state = nlohmann::json();
  m_dump = nlohmann::json();
  m_map = MapState{};
  m_passabilityMapId = -1;
  m_passability.clear();
  m_selectedEvent = 0;
  m_selection = nullptr;
  m_switchValues = nlohmann::json::array();
  m_variableValues = nlohmann::json::array();
  m_namesLoaded = m_valuesLoaded = false;
  m_statePending = m_mapPending = m_selectionPending = m_dumpPending = false;
  m_lastAttachAttempt = now();
  m_bringToFront = true;
  if (!m_console.empty()) {
    m_console.push_back({now(), "info", "--- play-test started ---"});
  }
  attach();
}

void DebuggerApp::attach() {
  if (m_inspector.start({.debugPort = m_options.debugPort,
                         .librarySource = std::string(ws::kOreInspectorScript),
                         .discoveryTimeout = std::chrono::hours(24), // Wait for the game to be started
                         .requestTimeout = std::chrono::seconds(30)})) {
    m_status = std::format("Waiting for a game on port {}", m_options.debugPort);
  } else {
    m_status = m_inspector.lastError();
  }
}

void DebuggerApp::onReady() {
  m_status = "Attached";
  m_log.push_back({now(), "ready", "ore_inspector.js attached"});
  m_statePending = m_mapPending = m_selectionPending = m_dumpPending = false;
  m_passabilityMapId = -1;
  m_inspector.request("subscribe", {{"topics", {"switches", "variables", "selfSwitches", "state"}}});
  loadSwitchesAndVariables();
  requestState();
  requestMap();
  requestDump();
}

void DebuggerApp::loadSwitchesAndVariables() {
  const auto names = [this](const char* path, std::vector< std::string >& out) {
    m_inspector.request("get", {{"path", path}, {"depth", 1}, {"maxItems", 100000}}, [this, &out](const nlohmann::json& result, std::string_view) {
      out.clear();
      if (result.is_array()) {
        for (const auto& name : result) {
          out.push_back(name.is_string() ? name.get< std::string >() : std::string{});
        }
      }
      m_namesLoaded = !m_switchNames.empty() || !m_variableNames.empty();
    });
  };
  names("$dataSystem.switches", m_switchNames);
  names("$dataSystem.variables", m_variableNames);
  m_inspector.request("get", {{"path", "$gameSwitches._data"}, {"depth", 1}, {"maxItems", 100000}},
                      [this](const nlohmann::json& result, std::string_view) { m_switchValues = result.is_array() ? result : nlohmann::json::array(); });
  m_inspector.request("get", {{"path", "$gameVariables._data"}, {"depth", 3}, {"maxItems", 100000}}, [this](const nlohmann::json& result, std::string_view) {
    m_variableValues = result.is_array() ? result : nlohmann::json::array();
    m_valuesLoaded = true;
  });
  m_lastValues = now();
}

void DebuggerApp::requestState() {
  m_statePending = true;
  m_lastState = now();
  m_inspector.request("state", nlohmann::json::object(), [this](const nlohmann::json& result, std::string_view error) {
    m_statePending = false;
    if (error.empty()) {
      // A snapshot taken in another scene (often Scene_Boot, before the game
      // objects exist) is stale: take a new one when the scene changes.
      const bool sceneChanged = str(m_state, "scene") != str(result, "scene");
      m_state = result;
      if (sceneChanged && !m_dump.is_null() && !m_dumpPending) {
        requestDump();
      }
    }
  });
}

void DebuggerApp::requestMap() {
  m_mapPending = true;
  m_lastMap = now();
  m_inspector.evaluate(kMapScript, [this](const nlohmann::json& result, std::string_view error) {
    m_mapPending = false;
    if (!error.empty() || !result.is_object()) {
      m_map.valid = false;
      return;
    }
    MapState map;
    map.valid = true;
    map.mapId = static_cast< int >(num(result, "mapId"));
    map.name = str(result, "name");
    map.displayName = str(result, "displayName");
    map.width = static_cast< int >(num(result, "width"));
    map.height = static_cast< int >(num(result, "height"));
    if (result.contains("player")) {
      map.playerX = static_cast< float >(num(result["player"], "x"));
      map.playerY = static_cast< float >(num(result["player"], "y"));
      map.playerDirection = static_cast< int >(num(result["player"], "dir", 2));
    }
    if (result.contains("interpreter")) {
      map.interpreterRunning = boolean(result["interpreter"], "running");
      map.interpreterEventId = static_cast< int >(num(result["interpreter"], "eventId"));
      map.interpreterIndex = static_cast< int >(num(result["interpreter"], "index"));
    }
    if (result.contains("events") && result["events"].is_array()) {
      for (const auto& e : result["events"]) {
        map.events.push_back({.id = static_cast< int >(num(e, "id")),
                              .name = str(e, "name"),
                              .x = static_cast< int >(num(e, "x")),
                              .y = static_cast< int >(num(e, "y")),
                              .rx = static_cast< float >(num(e, "rx")),
                              .ry = static_cast< float >(num(e, "ry")),
                              .direction = static_cast< int >(num(e, "dir", 2)),
                              .page = static_cast< int >(num(e, "page", -1)),
                              .image = str(e, "image"),
                              .erased = boolean(e, "erased"),
                              .running = boolean(e, "running")});
      }
    }
    m_map = std::move(map);
    if (m_map.mapId != m_passabilityMapId) {
      requestPassability(m_map.mapId);
    }
  });
}

void DebuggerApp::requestPassability(const int mapId) {
  m_passabilityMapId = mapId;
  m_passability.clear();
  m_inspector.evaluate(kPassabilityScript, [this](const nlohmann::json& result, std::string_view error) {
    if (error.empty() && result.is_object() && static_cast< int >(num(result, "mapId")) == m_passabilityMapId) {
      m_passability = str(result, "tiles");
    }
  });
}

void DebuggerApp::requestDump() {
  m_dumpPending = true;
  m_lastDumpRequest = now();
  m_inspector.request("dump", {{"depth", 64}}, [this](const nlohmann::json& result, std::string_view error) {
    m_dumpPending = false;
    if (error.empty()) {
      m_dump = result;
      m_dumpTime = now();
    } else {
      m_log.push_back({now(), "error", std::format("dump failed: {}", error)});
    }
  });
}

void DebuggerApp::requestSelection() {
  if (m_selectedEvent <= 0) {
    m_selection = nullptr;
    return;
  }
  m_selectionPending = true;
  m_lastSelection = now();
  m_inspector.request("get", {{"path", std::format("$gameMap._events[{}]", m_selectedEvent)}, {"depth", 3}},
                      [this](const nlohmann::json& result, std::string_view error) {
                        m_selectionPending = false;
                        m_selection = error.empty() ? result : nlohmann::json();
                      });
}

void DebuggerApp::update() {
  m_inspector.poll();

  const double t = now();
  if (m_inspector.state() == ws::GameInspector::State::Idle && m_options.autoAttach) {
    if (t - m_lastAttachAttempt > 2.0) {
      m_lastAttachAttempt = t;
      attach();
    }
  }
  if (!m_inspector.isReady()) {
    return;
  }
  if (!m_statePending && t - m_lastState > 0.5) {
    requestState();
  }
  if (!m_mapPending && t - m_lastMap > 0.2) {
    requestMap();
  }
  if (!m_selectionPending && m_selectedEvent > 0 && t - m_lastSelection > 0.5) {
    requestSelection();
  }
  if (t - m_lastValues > 5.0) {
    loadSwitchesAndVariables(); // Safety net; changes normally arrive as events
  }
  if (m_autoDump && !m_dumpPending && t - m_lastDumpRequest > m_autoDumpInterval) {
    requestDump();
  }
}

bool DebuggerApp::hasAllData() const {
  return m_inspector.isReady() && m_namesLoaded && m_valuesLoaded && m_state.is_object() && m_dump.is_object() && m_map.valid &&
         !m_passability.empty() && (m_selectedEvent <= 0 || m_selection.is_object());
}

// ---------------------------------------------------------------------------
// Paths and values
// ---------------------------------------------------------------------------
std::string DebuggerApp::childPath(const std::string& parent, const std::string& key) {
  const bool identifier = !key.empty() && (std::isalpha(static_cast< unsigned char >(key[0])) || key[0] == '_' || key[0] == '$') &&
                          std::all_of(key.begin(), key.end(), [](const char c) { return std::isalnum(static_cast< unsigned char >(c)) || c == '_' || c == '$'; });
  if (parent.empty()) {
    return key;
  }
  return identifier ? parent + "." + key : parent + "[" + nlohmann::json(key).dump() + "]";
}

std::string DebuggerApp::childPath(const std::string& parent, const std::size_t index) { return std::format("{}[{}]", parent, index); }

std::string DebuggerApp::valueText(const nlohmann::json& value) {
  if (value.is_string()) {
    return nlohmann::json(value).dump();
  }
  if (value.is_object() && value.contains("__ref")) {
    return "-> " + str(value, "__ref");
  }
  if (value.is_object() && value.contains("__type")) {
    const auto type = str(value, "__type");
    if (type == "object") {
      return std::format("<{}{}>", str(value, "class", "object"), boolean(value, "truncated") ? ", truncated" : "");
    }
    if (type == "array") {
      return std::format("<array of {}>", static_cast< long long >(num(value, "length")));
    }
    if (type == "function") {
      return std::format("<function {}>", str(value, "name"));
    }
    if (type == "undefined") {
      return "undefined";
    }
    if (type == "truncated") {
      return std::format("... {} more", static_cast< long long >(num(value, "remaining")));
    }
    return std::format("<{} {}>", type, str(value, "value"));
  }
  return value.dump();
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
std::string DebuggerApp::panelId(const std::string& id) { return "###ore_game_debugger_" + id; }

bool DebuggerApp::beginPanel(const char* title, const char* id) {
  if (m_options.hosted) {
    ImGui::SetNextWindowClass(&m_panelClass); // Panels only dock inside the debugger window
  }
  return ImGui::Begin((std::string(title) + panelId(id)).c_str());
}

bool DebuggerApp::draw(bool* open) {
  if (m_options.hosted) {
    // A window of its own: NoAutoMerge keeps it in a separate OS window even
    // when it is moved over the editor, and only debugger panels dock into it.
    ImGuiWindowClass host;
    host.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
    ImGui::SetNextWindowClass(&host);
    const ImGuiViewport* main = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(main->Pos + ImVec2(main->Size.x * 0.08f, main->Size.y * 0.08f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(std::min(main->Size.x * 0.84f, 1600.f * uiScale()), std::min(main->Size.y * 0.84f, 950.f * uiScale())), ImGuiCond_FirstUseEver);
    if (m_bringToFront) {
      m_bringToFront = false;
      ImGui::SetNextWindowFocus();
    }
    const bool visible = ImGui::Begin((std::string(ICON_FA_BUG " Game Debugger") + panelId("host")).c_str(), open,
                                      ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse);
    if (visible) {
      drawToolbar();
      m_dockLayout.dockSpace({}, ImGuiDockNodeFlags_None, &m_panelClass);
    }
    ImGui::End();
    if (!visible || (open && !*open)) {
      return open ? *open : true;
    }
  } else {
    drawToolbar();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {});
    ImGui::Begin("##ore_game_debugger_host", nullptr,
                 ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
                     ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    m_dockLayout.dockSpace();
    ImGui::End();
  }

  ++m_frame;
  if (m_frame == 3) {
    selectRequestedTabs();
  }

  drawOverview();
  drawStateTree();
  drawSwitches();
  drawVariables();
  drawMap();
  drawConsole();
  drawEventLog();
  return open ? *open : true;
}

void DebuggerApp::setupDockLayout() {
  // Panels only dock inside the debugger window
  m_panelClass.ClassId = ImHashStr("ORE Game Debugger");
  m_panelClass.DockingAllowUnclassed = false;

  // The console and event log along the bottom, the overview and game state on the left, switches and variables on
  // the right and the map in the middle
  m_dockLayout.addDockWidget(ImGui::DockArea::Bottom, panelId("console").c_str(), .27f);
  m_dockLayout.tabifyDockWidget(panelId("console").c_str(), panelId("eventlog").c_str());
  m_dockLayout.addDockWidget(ImGui::DockArea::Left, panelId("overview").c_str(), .30f);
  m_dockLayout.splitDockWidget(panelId("overview").c_str(), panelId("state").c_str(), ImGuiDir_Down, .58f);
  m_dockLayout.addDockWidget(ImGui::DockArea::Right, panelId("switches").c_str(), .30f);
  m_dockLayout.tabifyDockWidget(panelId("switches").c_str(), panelId("variables").c_str());
  m_dockLayout.addDockWidget(ImGui::DockArea::Center, panelId("map").c_str());
}

void DebuggerApp::drawToolbar() {
  if (!(m_options.hosted ? ImGui::BeginMenuBar() : ImGui::BeginMainMenuBar())) {
    return;
  }
  if (!m_options.hosted) {
    ImGui::TextUnformatted(ICON_FA_BUG " ORE Game Debugger");
    ImGui::Separator();
  }

  const auto state = m_inspector.state();
  const ImVec4 color = state == ws::GameInspector::State::Ready ? kColorOk : state == ws::GameInspector::State::Idle ? kColorError : kColorWarn;
  ImGui::TextColored(color, ICON_FA_CIRCLE);
  ImGui::TextUnformatted(m_status.c_str());
  ImGui::Separator();

  int port = m_options.debugPort;
  ImGui::BeginDisabled(state != ws::GameInspector::State::Idle);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
  if (ImGui::InputInt("##port", &port, 0)) {
    m_options.debugPort = static_cast< std::uint16_t >(std::clamp(port, 1, 65535));
  }
  ImGui::EndDisabled();
  if (state == ws::GameInspector::State::Idle) {
    if (ImGui::Button(ICON_FA_PLUG " Attach")) {
      m_options.autoAttach = true;
      attach();
    }
  } else if (ImGui::Button(ICON_FA_LINK_SLASH " Detach")) {
    m_options.autoAttach = false;
    m_inspector.stop();
    m_status = "Detached";
  }

  if (m_inspector.isReady()) {
    ImGui::Separator();
    const auto title = str(m_state, "title");
    ImGui::Text(ICON_FA_GAMEPAD " %s", title.empty() ? "(untitled)" : title.c_str());
    ImGui::TextColored(kColorMuted, "%s %s", str(m_state, "engine", "?").c_str(), str(m_state, "version").c_str());
  }
  if (m_options.hosted) {
    ImGui::EndMenuBar();
  } else {
    ImGui::EndMainMenuBar();
  }
}

void DebuggerApp::drawOverview() {
  if (!beginPanel(ICON_FA_GAUGE " Overview", "overview")) {
    ImGui::End();
    return;
  }
  if (!m_state.is_object()) {
    ImGui::TextColored(kColorMuted, "No game attached.");
    ImGui::End();
    return;
  }

  if (ImGui::BeginTable("overview", 2, ImGuiTableFlags_SizingFixedFit)) {
    const auto row = [](const char* label, const std::string& value, const ImVec4& color = ImVec4(1, 1, 1, 1)) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextColored(kColorMuted, "%s", label);
      ImGui::TableNextColumn();
      ImGui::TextColored(color, "%s", value.c_str());
    };
    row("Scene", str(m_state, "scene", "-"), kColorClass);
    if (m_map.valid) {
      row("Map", std::format("{:03d} {}  ({}x{})", m_map.mapId, m_map.name, m_map.width, m_map.height));
    }
    if (m_state.contains("player")) {
      const auto& p = m_state["player"];
      static constexpr const char* kDirections[] = {"", "", "down", "", "left", "", "right", "", "up"};
      const int dir = static_cast< int >(num(p, "direction", 2));
      row("Player", std::format("{}, {}  facing {}", num(p, "x"), num(p, "y"), dir >= 0 && dir <= 8 ? kDirections[dir] : "?"));
    }
    row("Gold", std::format("{}", static_cast< long long >(num(m_state, "gold"))), kColorNumber);
    row("Play time", formatPlaytime(num(m_state, "playtime")));
    row("Frame", std::format("{}", static_cast< long long >(num(m_state, "frameCount"))));
    if (m_map.valid) {
      row("Interpreter", m_map.interpreterRunning ? std::format("running event {} (command {})", m_map.interpreterEventId, m_map.interpreterIndex) : "idle",
          m_map.interpreterRunning ? kColorWarn : kColorMuted);
    }
    ImGui::EndTable();
  }

  if (m_state.contains("party") && m_state["party"].is_array() && !m_state["party"].empty()) {
    GroupBox partyGroup("Party", "##overview_party", {-FLT_MIN, 0});
    if (partyGroup.begin() && ImGui::BeginTable("party", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("Name");
      ImGui::TableSetupColumn("Lv", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("HP");
      ImGui::TableSetupColumn("MP");
      ImGui::TableHeadersRow();
      for (const auto& actor : m_state["party"]) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(str(actor, "name").c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%d", static_cast< int >(num(actor, "level")));
        ImGui::TableNextColumn();
        ImGui::TextColored(kColorOk, "%d", static_cast< int >(num(actor, "hp")));
        ImGui::TableNextColumn();
        ImGui::TextColored(kColorNumber, "%d", static_cast< int >(num(actor, "mp")));
      }
      ImGui::EndTable();
    }
    partyGroup.end();
  }
  ImGui::End();
}

void DebuggerApp::drawLeafValue(const nlohmann::json& value, const std::string& path, const bool editable) {
  ImGui::PushFont(m_fonts.mono, 0.f);
  ImGui::PushID(path.c_str());
  const bool canEdit = editable && !path.empty() && m_inspector.isReady() && (value.is_boolean() || value.is_number() || value.is_string());
  if (canEdit && value.is_boolean()) {
    bool v = value.get< bool >();
    if (ImGui::Checkbox("##v", &v)) {
      m_inspector.request("set", {{"path", path}, {"value", v}});
      requestDump();
    }
    ImGui::SameLine();
    ImGui::TextColored(kColorBool, v ? "true" : "false");
  } else if (canEdit && value.is_number()) {
    double v = value.get< double >();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::PushStyleColor(ImGuiCol_Text, kColorNumber);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    if (const auto edit = m_numberEdits.find(path); edit != m_numberEdits.end()) {
      v = edit->second; // Keep what the user typed until they finish
    }
    if (ImGui::InputDouble("##v", &v, 0, 0, "%.10g")) {
      m_numberEdits[path] = v;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      m_inspector.request("set", {{"path", path}, {"value", std::floor(v) == v && std::abs(v) < 9e15 ? nlohmann::json(static_cast< long long >(v)) : nlohmann::json(v)}});
      m_numberEdits.erase(path);
      requestDump();
    } else if (!ImGui::IsItemActive()) {
      m_numberEdits.erase(path);
    }
    ImGui::PopStyleColor(2);
  } else if (canEdit && value.is_string()) {
    std::string v = value.get< std::string >();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::PushStyleColor(ImGuiCol_Text, kColorString);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    if (ImGui::InputText("##v", &v, ImGuiInputTextFlags_EnterReturnsTrue)) {
      m_inspector.request("set", {{"path", path}, {"value", v}});
      requestDump();
    }
    ImGui::PopStyleColor(2);
  } else {
    const ImVec4 color = value.is_string() ? kColorString : value.is_number() ? kColorNumber : value.is_boolean() ? kColorBool : kColorMuted;
    ImGui::TextColored(color, "%s", valueText(value).c_str());
  }
  ImGui::PopID();
  ImGui::PopFont();
}

void DebuggerApp::drawJsonNode(const std::string& label, const nlohmann::json& value, const std::string& path, const bool editable) {
  ImGui::TableNextRow();
  ImGui::TableNextColumn();

  const bool container = (value.is_object() && !isSpecial(value)) || value.is_array();
  if (!container) {
    ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanFullWidth);
    if (ImGui::IsItemHovered() && !path.empty()) {
      ImGui::SetTooltip("%s", path.c_str());
    }
    ImGui::TableNextColumn();
    drawLeafValue(value, path, editable);
    return;
  }

  // Open nodes listed with --expand, and every ancestor of one.
  for (const auto& wanted : m_expandPaths) {
    if (wanted == path || (wanted.size() > path.size() && wanted.starts_with(path) && (wanted[path.size()] == '.' || wanted[path.size()] == '['))) {
      ImGui::SetNextItemOpen(true, ImGuiCond_Once);
      break;
    }
  }
  const bool open = ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_SpanFullWidth);
  if (ImGui::IsItemHovered() && !path.empty()) {
    ImGui::SetTooltip("%s", path.c_str());
  }
  ImGui::TableNextColumn();
  ImGui::PushFont(m_fonts.mono, 0.f);
  if (value.is_array()) {
    ImGui::TextColored(kColorMuted, "Array(%zu)", value.size());
  } else {
    const auto className = str(value, "__class");
    ImGui::TextColored(className.empty() ? kColorMuted : kColorClass, "%s", className.empty() ? std::format("{{{}}}", value.size()).c_str() : className.c_str());
  }
  ImGui::PopFont();
  if (!open) {
    return;
  }
  if (value.is_array()) {
    for (std::size_t i = 0; i < value.size(); ++i) {
      drawJsonNode(std::format("[{}]", i), value[i], childPath(path, i), editable);
    }
  } else {
    for (const auto& [key, child] : value.items()) {
      if (key == "__class") {
        continue;
      }
      drawJsonNode(key, child, childPath(path, key), editable);
    }
  }
  ImGui::TreePop();
}

void DebuggerApp::drawStateTree() {
  if (!beginPanel(ICON_FA_SITEMAP " Game State", "state")) {
    ImGui::End();
    return;
  }
  {
    ImGui::HBoxLayout layout("##state_header", {-FLT_MIN, 0});
    layout.addWidget();
    ImGui::BeginDisabled(!m_inspector.isReady() || m_dumpPending);
    if (ImGui::Button(ICON_FA_ROTATE " Refresh")) {
      requestDump();
    }
    ImGui::EndDisabled();
    layout.addWidget();
    ImGui::Checkbox("Auto", &m_autoDump);
    layout.addWidget();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
    ImGui::DragFloat("##interval", &m_autoDumpInterval, 0.1f, 0.5f, 60.f, "%.1fs");
    ImGui::SetNextItemWidth(layout.addWidget(1.f));
    ImGui::InputTextWithHint("##filter", ICON_FA_MAGNIFYING_GLASS " Filter top-level names", &m_treeFilter);
  }

  if (m_dump.is_object()) {
    const auto& meta = m_dump["meta"];
    ImGui::TextColored(kColorMuted, "%s objects, captured %.1fs ago in %s ms%s", meta.value("objects", nlohmann::json(0)).dump().c_str(), now() - m_dumpTime,
                       meta.value("milliseconds", nlohmann::json(0)).dump().c_str(), num(meta, "truncated") > 0 ? ", some values truncated" : "");
  }

  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * uiScale(), 0));
  if (m_dump.is_object() && ImGui::BeginTable("tree", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.55f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.45f);
    ImGui::TableHeadersRow();

    const auto section = [&](const char* title, const char* key, const char* pathPrefix, const bool defaultOpen) {
      if (!m_dump.contains(key) || !m_dump[key].is_object()) {
        return;
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      // Also open the section if an --expand path lives in it.
      bool open0 = defaultOpen;
      for (const auto& wanted : m_expandPaths) {
        for (const auto& [name, value] : m_dump[key].items()) {
          const std::string root = pathPrefix ? childPath(pathPrefix, name) : name;
          if (wanted == root || wanted.starts_with(root + ".") || wanted.starts_with(root + "[") || (pathPrefix && wanted.starts_with(pathPrefix))) {
            open0 = true;
          }
        }
      }
      ImGui::SetNextItemOpen(open0, ImGuiCond_Once);
      const bool open = ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen);
      ImGui::TableNextColumn();
      ImGui::TextColored(kColorMuted, "%zu", m_dump[key].size());
      if (!open) {
        return;
      }
      for (const auto& [name, value] : m_dump[key].items()) {
        if (name == "__class" || !containsIgnoreCase(name, m_treeFilter)) {
          continue;
        }
        const std::string path = pathPrefix ? childPath(pathPrefix, name) : name;
        drawJsonNode(name, value, path, true);
      }
      ImGui::TreePop();
    };
    section("Globals", "globals", nullptr, true);
    section("Class state", "statics", nullptr, false);
    section("Current scene", "scene", "SceneManager._scene", false);
    ImGui::EndTable();
  }
  ImGui::PopStyleVar();
  if (!m_dump.is_object()) {
    ImGui::TextColored(kColorMuted, m_inspector.isReady() ? "Loading..." : "No game attached.");
  }
  ImGui::End();
}

void DebuggerApp::drawSwitches() {
  if (!beginPanel(ICON_FA_TOGGLE_ON " Switches", "switches")) {
    ImGui::End();
    return;
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputTextWithHint("##filter", ICON_FA_MAGNIFYING_GLASS " Filter by id or name", &m_switchFilter);

  std::vector< int > rows;
  for (int id = 1; id < static_cast< int >(m_switchNames.size()); ++id) {
    if (containsIgnoreCase(std::format("{:04d} {}", id, m_switchNames[id]), m_switchFilter)) {
      rows.push_back(id);
    }
  }
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * uiScale(), 0));
  if (ImGui::BeginTable("switches", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Name");
    ImGui::TableSetupColumn("On", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast< int >(rows.size()));
    while (clipper.Step()) {
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
        const int id = rows[i];
        ImGui::TableNextRow();
        if (id < static_cast< int >(m_switchChanged.size())) {
          const double age = now() - m_switchChanged[id];
          if (age < 2.0) {
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(0.95f, 0.80f, 0.35f, static_cast< float >(0.45 * (1.0 - age / 2.0)))));
          }
        }
        ImGui::TableNextColumn();
        ImGui::PushFont(m_fonts.mono, 0.f);
        ImGui::TextColored(kColorMuted, "%04d", id);
        ImGui::PopFont();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(m_switchNames[id].empty() ? "" : m_switchNames[id].c_str());
        ImGui::TableNextColumn();
        bool on = id < static_cast< int >(m_switchValues.size()) && m_switchValues[id].is_boolean() && m_switchValues[id].get< bool >();
        ImGui::PushID(id);
        if (ImGui::Checkbox("##on", &on) && m_inspector.isReady()) {
          m_inspector.request("call", {{"path", "$gameSwitches.setValue"}, {"args", {id, on}}});
        }
        ImGui::PopID();
      }
    }
    ImGui::EndTable();
  }
  ImGui::PopStyleVar();
  ImGui::End();
}

void DebuggerApp::drawVariables() {
  if (!beginPanel(ICON_FA_HASHTAG " Variables", "variables")) {
    ImGui::End();
    return;
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputTextWithHint("##filter", ICON_FA_MAGNIFYING_GLASS " Filter by id or name", &m_variableFilter);

  std::vector< int > rows;
  for (int id = 1; id < static_cast< int >(m_variableNames.size()); ++id) {
    if (containsIgnoreCase(std::format("{:04d} {}", id, m_variableNames[id]), m_variableFilter)) {
      rows.push_back(id);
    }
  }
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * uiScale(), 0));
  if (ImGui::BeginTable("variables", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.55f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.45f);
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast< int >(rows.size()));
    while (clipper.Step()) {
      for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
        const int id = rows[i];
        ImGui::TableNextRow();
        if (id < static_cast< int >(m_variableChanged.size())) {
          const double age = now() - m_variableChanged[id];
          if (age < 2.0) {
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(0.95f, 0.80f, 0.35f, static_cast< float >(0.45 * (1.0 - age / 2.0)))));
          }
        }
        ImGui::TableNextColumn();
        ImGui::PushFont(m_fonts.mono, 0.f);
        ImGui::TextColored(kColorMuted, "%04d", id);
        ImGui::PopFont();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(m_variableNames[id].c_str());
        ImGui::TableNextColumn();
        // Game_Variables.value() reads `_data[id] || 0`: holes in the sparse array are 0.
        nlohmann::json value = id < static_cast< int >(m_variableValues.size()) ? m_variableValues[id] : nlohmann::json();
        if (value.is_null() || (value.is_object() && value.value("__type", "") == "undefined")) {
          value = 0;
        }
        ImGui::PushID(id);
        if (value.is_number()) {
          double v = value.get< double >();
          ImGui::SetNextItemWidth(-FLT_MIN);
          ImGui::PushFont(m_fonts.mono, 0.f);
          ImGui::PushStyleColor(ImGuiCol_Text, v != 0 ? kColorNumber : kColorMuted);
          const std::string key = std::format("variable:{}", id);
          if (const auto edit = m_numberEdits.find(key); edit != m_numberEdits.end()) {
            v = edit->second;
          }
          if (ImGui::InputDouble("##v", &v, 0, 0, "%.10g")) {
            m_numberEdits[key] = v;
          }
          if (ImGui::IsItemDeactivatedAfterEdit() && m_inspector.isReady()) {
            m_inspector.request("call", {{"path", "$gameVariables.setValue"}, {"args", {id, std::floor(v) == v ? nlohmann::json(static_cast< long long >(v)) : nlohmann::json(v)}}});
            m_numberEdits.erase(key);
          } else if (!ImGui::IsItemActive()) {
            m_numberEdits.erase(key);
          }
          ImGui::PopStyleColor();
          ImGui::PopFont();
        } else {
          drawLeafValue(value, {}, false);
          if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", value.dump(2).c_str());
          }
        }
        ImGui::PopID();
      }
    }
    ImGui::EndTable();
  }
  ImGui::PopStyleVar();
  ImGui::End();
}

void DebuggerApp::drawMap() {
  if (!beginPanel(ICON_FA_MAP " Map", "map")) {
    ImGui::End();
    return;
  }
  if (!m_map.valid) {
    ImGui::TextColored(kColorMuted, m_inspector.isReady() ? "No map loaded (the game isn't on a map yet)." : "No game attached.");
    ImGui::End();
    return;
  }

  {
    ImGui::HBoxLayout layout("##map_header", {-FLT_MIN, 0});
    layout.addWidget();
    ImGui::Text(ICON_FA_MAP_LOCATION_DOT " %03d %s", m_map.mapId, m_map.name.c_str());
    if (!m_map.displayName.empty()) {
      layout.addWidget();
      ImGui::TextColored(kColorMuted, "\"%s\"", m_map.displayName.c_str());
    }
    layout.addWidget();
    ImGui::TextColored(kColorMuted, "%dx%d, %zu events", m_map.width, m_map.height, m_map.events.size());
    layout.addStretch();
  }

  const float selectionHeight = m_selectedEvent > 0 ? ImGui::GetContentRegionAvail().y * 0.38f : 0.f;
  const float dpi = uiScale();
  const float toolbarHeight = ImGui::GetFrameHeightWithSpacing();
  const ImVec2 view = ImGui::GetContentRegionAvail() - ImVec2(0, selectionHeight + toolbarHeight);
  if (m_map.width > 0 && m_map.height > 0 && view.x > 8 && view.y > 8) {
    // Fit: whole map visible, capped at 100% (48 px tiles).
    const float fitTile = std::clamp(std::floor(std::min(view.x / m_map.width, view.y / m_map.height)), 2.f, std::floor(48.f * dpi));
    drawMapToolbar(fitTile);
    const float tile = m_mapTile > 0.f ? std::max(2.f, std::round(m_mapTile * dpi)) : fitTile;
    const ImVec2 size(tile * m_map.width, tile * m_map.height);
    // Centred when smaller than the view.
    const ImVec2 pad(std::max(0.f, std::floor((view.x - size.x) * 0.5f)), std::max(0.f, std::floor((view.y - size.y) * 0.5f)));

    // Scroll for this frame: keep the zoom anchor in place, or follow the player.
    const ImVec2 maxScroll(std::max(0.f, size.x - view.x), std::max(0.f, size.y - view.y));
    std::optional< ImVec2 > scroll;
    if (m_mapAnchorTile) {
      scroll = *m_mapAnchorTile * tile + pad - m_mapAnchorView;
      m_mapAnchorTile.reset();
    } else if (m_mapFollowPlayer) {
      scroll = ImVec2((m_map.playerX + 0.5f) * tile, (m_map.playerY + 0.5f) * tile) + pad - view * 0.5f;
    }
    if (scroll) {
      ImGui::SetNextWindowScroll(ImVec2(std::clamp(scroll->x, 0.f, maxScroll.x), std::clamp(scroll->y, 0.f, maxScroll.y)));
    }

    ImGui::BeginChild("##mapview", view, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 origin = ImGui::GetCursorScreenPos() + pad;
    m_mapViewSize = view;
    m_mapViewScroll = ImVec2(ImGui::GetScrollX(), ImGui::GetScrollY());
    m_mapViewPad = pad;
    const ImVec2 viewMin = ImGui::GetWindowPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    // Only the visible tiles.
    const ImVec4 clip = draw->GetClipRectMax().x > 0 ? ImVec4(draw->GetClipRectMin().x, draw->GetClipRectMin().y, draw->GetClipRectMax().x, draw->GetClipRectMax().y) : ImVec4();
    const int x0 = std::clamp(static_cast< int >(std::floor((clip.x - origin.x) / tile)), 0, m_map.width);
    const int y0 = std::clamp(static_cast< int >(std::floor((clip.y - origin.y) / tile)), 0, m_map.height);
    const int x1 = std::clamp(static_cast< int >(std::ceil((clip.z - origin.x) / tile)), 0, m_map.width);
    const int y1 = std::clamp(static_cast< int >(std::ceil((clip.w - origin.y) / tile)), 0, m_map.height);

    const ImU32 passable = IM_COL32(58, 66, 78, 255);
    const ImU32 blocked = IM_COL32(28, 31, 38, 255);
    const ImU32 gridColor = IM_COL32(255, 255, 255, 18);
    const bool havePassability = static_cast< int >(m_passability.size()) == m_map.width * m_map.height;
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        const bool open = !havePassability || m_passability[y * m_map.width + x] == '.';
        const ImVec2 a = origin + ImVec2(x * tile, y * tile);
        draw->AddRectFilled(a, a + ImVec2(tile, tile), open ? passable : blocked);
      }
    }
    if (tile >= 8 * dpi) {
      for (int x = x0; x <= x1; ++x) {
        draw->AddLine(origin + ImVec2(x * tile, y0 * tile), origin + ImVec2(x * tile, y1 * tile), gridColor);
      }
      for (int y = y0; y <= y1; ++y) {
        draw->AddLine(origin + ImVec2(x0 * tile, y * tile), origin + ImVec2(x1 * tile, y * tile), gridColor);
      }
    }

    // The canvas: left click selects, right/middle drag pans, Ctrl+wheel zooms.
    ImGui::SetCursorScreenPos(origin);
    ImGui::InvisibleButton("##mapcanvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool canvasHovered = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.f))) {
      m_mapFollowPlayer = false;
      ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseDelta.x);
      ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
    }
    const bool viewHovered = ImGui::IsWindowHovered();
    if (viewHovered && io.MouseWheel != 0.f) {
      if (io.KeyCtrl) {
        const float current = m_mapTile > 0.f ? m_mapTile : fitTile / dpi;
        setMapZoom(current * std::pow(1.25f, io.MouseWheel), fitTile, io.MousePos - viewMin);
      } else {
        // Plain wheel scrolls (Shift: sideways); the window's own wheel handling is off so Ctrl+wheel doesn't scroll too.
        const float step = tile * 3.f;
        if (io.KeyShift) {
          ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseWheel * step);
        } else {
          ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseWheel * step);
        }
        ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseWheelH * step);
        m_mapFollowPlayer = false;
      }
    }

    // Events
    const ImVec2 mouse = io.MousePos;
    const MapEvent* hovered = nullptr;
    for (const auto& e : m_map.events) {
      const ImVec2 a = origin + ImVec2(e.rx * tile, e.ry * tile);
      const ImVec2 b = a + ImVec2(tile, tile);
      if (b.x < clip.x || b.y < clip.y || a.x > clip.z || a.y > clip.w) {
        continue;
      }
      const float pad = std::max(dpi, tile * 0.12f);
      ImU32 color = e.image.empty() ? IM_COL32(120, 170, 120, 200) : IM_COL32(110, 160, 235, 230);
      if (e.erased || e.page < 0) {
        color = IM_COL32(110, 110, 120, 120);
      }
      if (e.running) {
        color = IM_COL32(245, 175, 60, 255);
      }
      draw->AddRectFilled(a + ImVec2(pad, pad), b - ImVec2(pad, pad), color, tile * 0.18f);
      if (e.id == m_selectedEvent) {
        draw->AddRect(a, b, IM_COL32(255, 255, 255, 255), tile * 0.18f, 0, std::max(1.5f * dpi, tile * 0.08f));
      }
      if (tile >= 16 * dpi) {
        const std::string label = std::to_string(e.id);
        const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
        // Labels grow with the zoom up to twice the font size.
        const float scale = std::min(tile >= 64 * dpi ? 2.f : 1.f, (tile - 2 * pad) / std::max(textSize.x, textSize.y));
        draw->AddText(nullptr, ImGui::GetFontSize() * scale, a + (ImVec2(tile, tile) - textSize * scale) * 0.5f, IM_COL32(15, 18, 24, 255), label.c_str());
      }
      if (canvasHovered && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y) {
        hovered = &e;
      }
    }

    // Player: a triangle pointing the way it faces.
    {
      const ImVec2 c = origin + ImVec2((m_map.playerX + 0.5f) * tile, (m_map.playerY + 0.5f) * tile);
      const float r = tile * 0.38f;
      ImVec2 dir(0, 1);
      switch (m_map.playerDirection) {
      case 4:
        dir = ImVec2(-1, 0);
        break;
      case 6:
        dir = ImVec2(1, 0);
        break;
      case 8:
        dir = ImVec2(0, -1);
        break;
      default:
        break;
      }
      const ImVec2 side(-dir.y, dir.x);
      draw->AddCircleFilled(c, r * 1.15f, IM_COL32(255, 255, 255, 40));
      draw->AddTriangleFilled(c + dir * r, c - dir * r * 0.7f + side * r * 0.8f, c - dir * r * 0.7f - side * r * 0.8f, IM_COL32(250, 95, 120, 255));
    }

    if (hovered) {
      ImGui::BeginTooltip();
      ImGui::Text("Event %d: %s", hovered->id, hovered->name.c_str());
      ImGui::TextColored(kColorMuted, "at %d, %d  page %d%s", hovered->x, hovered->y, hovered->page + 1, hovered->erased ? "  (erased)" : "");
      if (!hovered->image.empty()) {
        ImGui::TextColored(kColorMuted, "image %s", hovered->image.c_str());
      }
      if (hovered->running) {
        ImGui::TextColored(kColorWarn, "running");
      }
      ImGui::EndTooltip();
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x == 0 && ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).y == 0) {
        m_selectedEvent = hovered->id;
        m_selection = nullptr;
        requestSelection();
      }
    } else if (canvasHovered) {
      const int tx = static_cast< int >(std::floor((mouse.x - origin.x) / tile));
      const int ty = static_cast< int >(std::floor((mouse.y - origin.y) / tile));
      if (tx >= 0 && ty >= 0 && tx < m_map.width && ty < m_map.height) {
        ImGui::SetTooltip("%d, %d", tx, ty);
      }
    }

    // Keyboard zoom while the map has focus.
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
      const float current = m_mapTile > 0.f ? m_mapTile : fitTile / dpi;
      if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Equal) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadAdd)) {
        setMapZoom(current * 1.25f, fitTile, std::nullopt);
      } else if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Minus) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadSubtract)) {
        setMapZoom(current / 1.25f, fitTile, std::nullopt);
      } else if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_0)) {
        m_mapTile = 0.f;
      }
    }
    ImGui::EndChild();
  }

  if (m_selectedEvent > 0) {
    drawSelection();
  }
  ImGui::End();
}

// Zoom (tile size at 100% UI scale) keeping `anchor` (a point in the view,
// default its centre) on the same map position.
void DebuggerApp::setMapZoom(const float tile, const float fitTile, const std::optional< ImVec2 > anchor) {
  const float dpi = uiScale();
  const float current = m_mapTile > 0.f ? m_mapTile * dpi : fitTile;
  const float next = std::clamp(tile, 4.f, 48.f * 8.f); // 8% .. 800%
  // From the view as drawn last frame (size, scroll and centring padding).
  if (m_mapViewSize.x > 0 && current > 0) {
    const ImVec2 at = anchor ? *anchor : m_mapViewSize * 0.5f;
    m_mapAnchorTile = (m_mapViewScroll + at - m_mapViewPad) / current;
    m_mapAnchorView = at;
  }
  m_mapTile = next;
  m_mapFollowPlayer = m_mapFollowPlayer && next * dpi > fitTile;
}

void DebuggerApp::drawMapToolbar(const float fitTile) {
  const float dpi = uiScale();
  const float current = m_mapTile > 0.f ? m_mapTile : fitTile / dpi;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6 * dpi, 2 * dpi));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2 * dpi, ImGui::GetStyle().ItemSpacing.y));
  ImGui::HBoxLayout layout("##map_toolbar", {-FLT_MIN, 0});
  layout.addWidget();
  if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS_MINUS)) {
    setMapZoom(current / 1.25f, fitTile, std::nullopt);
  }
  ImGui::SetItemTooltip("Zoom out (Ctrl+wheel, Ctrl+-)");
  layout.addWidget();
  float percent = current / 48.f * 100.f;
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
  if (ImGui::SliderFloat("##zoom", &percent, 8.f, 800.f, "%.0f%%", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp)) {
    setMapZoom(percent / 100.f * 48.f, fitTile, std::nullopt);
  }
  layout.addWidget();
  if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS_PLUS)) {
    setMapZoom(current * 1.25f, fitTile, std::nullopt);
  }
  ImGui::SetItemTooltip("Zoom in (Ctrl+wheel, Ctrl+=)");
  ImGui::PopStyleVar();
  layout.addSpacing(ImGui::GetStyle().ItemSpacing.x);
  layout.addWidget();
  if (ImGui::Selectable("Fit", m_mapTile == 0.f, ImGuiSelectableFlags_None, ImGui::CalcTextSize("Fit") + ImVec2(8 * dpi, 0))) {
    m_mapTile = 0.f;
    m_mapFollowPlayer = false;
  }
  ImGui::SetItemTooltip("Fit the whole map (Ctrl+0)");
  layout.addWidget();
  if (ImGui::Selectable("100%", m_mapTile == 48.f, ImGuiSelectableFlags_None, ImGui::CalcTextSize("100%") + ImVec2(8 * dpi, 0))) {
    setMapZoom(48.f, fitTile, std::nullopt);
  }
  layout.addWidget();
  ImGui::BeginDisabled(m_mapTile == 0.f);
  ImGui::Checkbox(ICON_FA_CROSSHAIRS " Follow player", &m_mapFollowPlayer);
  ImGui::EndDisabled();
  layout.addStretch();
  ImGui::PopStyleVar();
}

void DebuggerApp::drawSelection() {
  const auto it = std::find_if(m_map.events.begin(), m_map.events.end(), [this](const MapEvent& e) { return e.id == m_selectedEvent; });
  GroupBox selectionGroup(it != m_map.events.end() ? std::format("Event {}: {}", m_selectedEvent, it->name) : std::format("Event {}", m_selectedEvent), "##map_selection", {-FLT_MIN, -FLT_MIN});
  if (selectionGroup.begin()) {
    bool closed = false;
    {
      ImGui::HBoxLayout layout("##map_selection_header", {-FLT_MIN, 0});
      layout.addWidget();
      if (!m_selection.is_object()) {
        ImGui::TextColored(kColorMuted, "Loading...");
      }
      layout.addStretch();
      layout.addWidget();
      closed = ImGui::SmallButton(ICON_FA_XMARK);
      ImGui::SetItemTooltip("Deselect the event");
    }
    if (closed) {
      m_selectedEvent = 0;
      m_selection = nullptr;
    } else if (m_selection.is_object()) {
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * uiScale(), 0));
      if (ImGui::BeginTable("selection", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.5f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.5f);
        const std::string base = std::format("$gameMap._events[{}]", m_selectedEvent);
        for (const auto& [key, value] : m_selection.items()) {
          if (key != "__class") {
            drawJsonNode(key, value, childPath(base, key), true);
          }
        }
        ImGui::EndTable();
      }
      ImGui::PopStyleVar();
    }
  }
  selectionGroup.end();
}

void DebuggerApp::drawConsole() {
  if (!beginPanel(ICON_FA_TERMINAL " Console", "console")) {
    ImGui::End();
    return;
  }
  {
    ImGui::HBoxLayout layout("##console_header", {-FLT_MIN, 0});
    layout.addWidget();
    if (ImGui::SmallButton(ICON_FA_TRASH " Clear")) {
      m_console.clear();
    }
    layout.addWidget();
    ImGui::Checkbox("Auto-scroll", &m_consoleAutoScroll);
    layout.addWidget();
    ImGui::TextColored(kColorMuted, "%zu lines", m_console.size());
    layout.addStretch();
  }
  ImGui::BeginChild("lines", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  ImGui::PushFont(m_fonts.mono, 0.f);
  ImGuiListClipper clipper;
  clipper.Begin(static_cast< int >(m_console.size()));
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      const auto& line = m_console[i];
      const ImVec4 color = line.level == "error" || line.level == "exception" ? kColorError : line.level == "warning" || line.level == "warn" ? kColorWarn : ImVec4(0.85f, 0.87f, 0.9f, 1.f);
      ImGui::TextColored(kColorMuted, "%8.2f", line.time);
      ImGui::SameLine();
      ImGui::TextColored(color, "%s", line.text.c_str());
    }
  }
  // Stay pinned to the newest line unless the user scrolled up.
  if (m_consoleAutoScroll && (m_consoleLinesSeen != m_console.size()) && ImGui::GetScrollY() >= m_consoleLastMaxY - 4) {
    ImGui::SetScrollY(ImGui::GetScrollMaxY() + 10000.f); // Clamped to the real bottom next frame
  }
  m_consoleLinesSeen = m_console.size();
  m_consoleLastMaxY = ImGui::GetScrollMaxY();
  ImGui::PopFont();
  ImGui::EndChild();
  ImGui::End();
}

void DebuggerApp::drawEventLog() {
  if (!beginPanel(ICON_FA_LIST " Event Log", "eventlog")) {
    ImGui::End();
    return;
  }
  if (ImGui::SmallButton(ICON_FA_TRASH " Clear")) {
    m_log.clear();
  }
  if (ImGui::BeginTable("log", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Event", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Details");
    ImGui::TableHeadersRow();
    ImGui::PushFont(m_fonts.mono, 0.f);
    for (auto it = m_log.rbegin(); it != m_log.rend(); ++it) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextColored(kColorMuted, "%8.2f", it->time);
      ImGui::TableNextColumn();
      ImGui::TextColored(it->event == "error" || it->event == "detached" ? kColorError : kColorClass, "%s", it->event.c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(it->text.c_str());
    }
    ImGui::PopFont();
    ImGui::EndTable();
  }
  ImGui::End();
}
