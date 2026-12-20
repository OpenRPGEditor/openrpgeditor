#include "Editor/Debug/GameDebug.hpp"
#include "Editor/Debug/DebugMap.hpp"
#include "Editor/Debug/DebugState.hpp"
#include "Editor/Debug/DebugValue.hpp"
#include "glacier/core/ClipboardManager.hpp"
#if ORE_GAME_DEBUGGER
#include "Editor/Tools/GameDebugger/GameInspector.hpp"
#include "OreInspectorScript.hpp"
#endif
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <deque>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>

namespace editor {
using namespace glacier;
namespace {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
enum Tab { Overview, Switches, Variables, Events, Console, Log };
constexpr const char* titles[] = {"Overview", "Switches", "Variables", "Map Events", "Console", "Event Log"};

Json read(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return {};
  auto json = Json::parse(file, nullptr, false);
  return json.is_discarded() ? Json{} : json;
}
const Json& field(const Json& object, const char* key) {
  static const Json empty;
  const auto it = object.find(key);
  return it == object.end() ? empty : *it;
}
std::string display(const Json& value) {
  if (value.is_string())
    return value.get<std::string>();
  return value.is_null() ? "" : value.dump(-1, ' ', false, Json::error_handler_t::replace);
}
int asPort(std::string_view value) {
  int port = 0;
  auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), port);
  return ec == std::errc{} && end == value.data() + value.size() && port >= 1 && port <= 65535 ? port : 0;
}
int projectPort(const std::filesystem::path& data) {
  const auto args = display(field(read(data.parent_path() / "package.json"), "chromium-args"));
  constexpr std::string_view flag = "--remote-debugging-port=";
  auto start = args.find(flag);
  if (start != std::string::npos) {
    start += flag.size();
    if (int p = asPort(std::string_view(args).substr(start, args.find_first_not_of("0123456789", start) - start)))
      return p;
  }
  return 9222;
}
bool matches(std::string_view text, std::string_view term) {
  return term.empty() || std::search(text.begin(), text.end(), term.begin(), term.end(), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != text.end();
}
#if ORE_GAME_DEBUGGER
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

// Request only the fields displayed in the event list. The full map includes tiles and command lists.
constexpr std::string_view eventSnapshot = R"JS((function(){
 if(typeof $gameMap==="undefined" || !$gameMap || !$gameMap.mapId())return [];
 var interpreter=$gameMap._interpreter;
 return $gameMap.events().map(function(e){
   var data=e.event();
   var running=(e._interpreter && e._interpreter.isRunning()) ||
     (interpreter && interpreter.isRunning() && interpreter.eventId()===e.eventId());
   return {id:e.eventId(),name:data?data.name:"",x:e.x,y:e.y,page:e._pageIndex+1,
           running:!!running,erased:!!e._erased};
 });
})())JS";
#endif
} // namespace
struct GameDebugPanel::Impl {
  Label *portLabel{}, *status{}, *summary{}, *detail{};
  LineEdit *port{}, *filter{}, *value{};
  PushButton *connect{}, *refresh{}, *apply{}, *clear{}, *copy{};
  TabWidget* tabs{};
  TableView *grid{}, *overview{}, *output{};
  TabWidget *side{}, *bottom{};
  Label *heading{}, *stateHeading{}, *mapHeading{}, *count{};
  CheckBox* follow{};
  DebugMap* map{};
  DebugState* tree{};
  Widget* activePane{};
  bool wide{}, pendingMap{}, pendingSelection{}, pendingDump{};
  void updateLog() {
    if (!wide)
      return;
    const auto& lines = bottom->currentIndex() == 0 ? console : log;
    output->clearRows();
    for (auto it = lines.rbegin(); it != lines.rend(); ++it)
      output->addRow({it->first, it->second});
    count->setText(std::format("{} {}", lines.size(), tr("lines")));
    if (follow->isChecked() && !lines.empty())
      output->setSelectedRow(int(lines.size()) - 1);
  }
  void updateOverview() {
    overview->clearRows();
    auto row = [this](const char* name, std::string text) { overview->addRow({tr(name), std::move(text)}); };
    if (!live()) {
      row("Game", display(field(system, "gameTitle")));
      row("Start map", display(field(system, "startMapId")));
      return;
    }
    const auto& player = field(state, "player");
    row("Scene", display(field(state, "scene")));
    row("Map", display(field(state, "mapId")));
    row("Player", std::format("{}, {}", display(field(player, "x")), display(field(player, "y"))));
    row("Gold", display(field(state, "gold")));
    row("Play time", display(field(state, "playtime")) + " s");
    row("Frame", display(field(state, "frameCount")));
    const auto& party = field(state, "party");
    if (party.is_array())
      for (const auto& actor : party)
        overview->addRow({display(field(actor, "name")), std::format("Lv {}    HP {}    MP {}", display(field(actor, "level")), display(field(actor, "hp")), display(field(actor, "mp")))});
  }
  Vec2 pointer{};
  Json system, maps, state, events;
  std::array<Json, 2> names, values;
  using Lines = std::deque<std::pair<std::string, std::string>>;
  Lines console, log;
  std::vector<int> ids;
  bool dirty = true, changing = false;
  ScopedConnection language;
#if ORE_GAME_DEBUGGER
  ws::GameInspector inspector;
  Clock::time_point nextState{}, nextValues{};
  bool statePending{}, eventsPending{};
  std::array<bool, 2> valuePending{};
#endif

  int tab() const { return tabs->currentIndex(); }
  bool live() const {
#if ORE_GAME_DEBUGGER
    return inspector.isReady();
#else
    return false;
#endif
  }
  bool active() const {
#if ORE_GAME_DEBUGGER
    return inspector.state() != ws::GameInspector::State::Idle;
#else
    return false;
#endif
  }
  void message(std::string text) { status->setText(std::move(text)); }
  void append(Lines& lines, std::string_view kind, std::string_view text) {
    lines.emplace_front(kind, text.substr(0, 4096));
    if (lines.size() > 500)
      lines.pop_back();
    if (wide)
      updateLog();
    if ((&lines == &console && tab() == Console) || (&lines == &log && tab() == Log))
      dirty = true;
  }
  void labels() {
    portLabel->setText(tr("Local port"));
    heading->setText(tr("Overview"));
    stateHeading->setText(tr("Game State"));
    mapHeading->setText(tr("Map"));
    follow->setText(tr("Auto-scroll"));
    side->setTabText(0, tr("Switches"));
    side->setTabText(1, tr("Variables"));
    bottom->setTabText(0, tr("Console"));
    bottom->setTabText(1, tr("Event Log"));
    connect->setText(tr(active() ? "Detach" : "Attach"));
    port->setEnabled(!active());
    refresh->setText(tr("Refresh"));
    refresh->setEnabled(live());
    filter->setPlaceholderText(tr("Filter rows"));
    value->setPlaceholderText(tr("Number"));
    clear->setText(tr("Clear"));
    copy->setText(tr("Copy row"));
    for (size_t i = 0; i < std::size(titles); ++i)
      tabs->setTabText(int(i), tr(i == Events && !live() ? "Maps" : titles[i]));
#if !ORE_GAME_DEBUGGER
    connect->setEnabled(false);
    port->setEnabled(false);
#endif
    dirty = true;
  }
  void offline() {
    state = events = Json{};
    pendingMap = pendingSelection = pendingDump = false;
    tree->setLive(false);
    map->clear();
    names = {field(system, "switches"), field(system, "variables")};
    values = {};
#if ORE_GAME_DEBUGGER
    statePending = eventsPending = false;
    valuePending = {};
    message(tr("Project data only. Connect to a local play-test to edit values."));
#else
    message(tr("Project data only. This build has no live inspector."));
#endif
    labels();
    rebuild(true);
  }
  int selected() const {
    int row = grid->selectedRow();
    return row >= 0 && row < int(ids.size()) ? ids[row] : -1;
  }
  void selection(bool reset) {
    const int id = selected();
    const bool editable = live() && id > 0 && (tab() == Switches || tab() == Variables) && values[tab() - Switches].is_array() && (tab() == Switches || debug::variable(values[1], id).is_number());
    apply->setVisible(tab() == Switches || tab() == Variables);
    apply->setEnabled(editable);
    apply->setText(tr(tab() == Switches ? "Toggle switch" : "Set variable"));
    value->setVisible(tab() == Variables);
    value->setEnabled(editable);
    clear->setVisible(wide || tab() == Console || tab() == Log);
    copy->setEnabled(id >= 0);
    if (reset) {
      value->setText(tab() == Variables && editable ? std::string(grid->cellText(grid->selectedRow(), 2)) : "");
    }
    std::string text;
    if (id >= 0) {
      for (int col = 0; col < grid->columnCount(); ++col) {
        if (col)
          text += "   ";
        text += grid->cellText(grid->selectedRow(), col);
      }
    }
    detail->setText(text);
  }
  std::string dataValue(int index, int id) const {
    const auto& array = values[index];
    if (!array.is_array())
      return "—";
    if (index == 1)
      return debug::variable(array, id).dump();
    if (id >= int(array.size()) || array[id].is_null())
      return index == 0 ? "OFF" : "0";
    if (index == 0)
      return array[id] == true ? "ON" : "OFF";
    return array[id].dump(-1, ' ', false, Json::error_handler_t::replace);
  }
  void rebuild(bool reset = false) {
    const int previous = reset ? -1 : selected();
    const int page = tab();
    const auto& player = field(state, "player");
    auto title = display(live() ? field(state, "title") : field(system, "gameTitle"));
    if (live())
      title += std::format("    {}    {} {}    ({}, {})", display(field(state, "scene")), tr("Map"), display(field(state, "mapId")), display(field(player, "x")), display(field(player, "y")));
    summary->setText(title);
    if (wide)
      updateOverview();
    std::vector<int> newIds;
    std::vector<std::vector<std::string>> rows;
    auto add = [&](int id, std::vector<std::string> row) {
      if (!std::ranges::any_of(row, [&](const std::string& cell) { return matches(cell, filter->text()); }))
        return;
      newIds.push_back(id);
      rows.push_back(std::move(row));
    };
    grid->setFirstColumnWidth(wide ? 62 : 100);
    if (page == Overview) {
      grid->setHeaders({tr("Property"), tr("Value")});
      grid->setFirstColumnWidth(190);
      if (live()) {
        int id = 0;
        for (auto [key, label] :
             {std::pair{"engine", "Engine"}, {"version", "Version"}, {"scene", "Scene"}, {"frameCount", "Frame"}, {"mapId", "Map ID"}, {"playtime", "Seconds played"}, {"gold", "Gold"}})
          add(id++, {tr(label), display(field(state, key))});
        add(id++, {tr("Player"), display(player)});
        const auto& party = field(state, "party");
        if (party.is_array())
          for (const auto& actor : party)
            add(id++, {display(field(actor, "name")), std::format("{} {}    HP {}    MP {}", tr("Level"), display(field(actor, "level")), display(field(actor, "hp")), display(field(actor, "mp")))});
      } else {
        int id = 0;
        for (auto [key, label] :
             {std::pair{"gameTitle", "Game title"}, {"startMapId", "Start map"}, {"startX", "Start X"}, {"startY", "Start Y"}, {"currencyUnit", "Currency"}, {"partyMembers", "Starting party"}})
          add(id++, {tr(label), display(field(system, key))});
      }
    } else if (page == Switches || page == Variables) {
      grid->setHeaders({tr("ID"), tr("Name"), tr("Value")});
      const int index = page - Switches;
      const auto& list = names[index];
      const size_t count = list.is_array() ? list.size() : 0;
      for (size_t i = 1; i < count; ++i)
        add(int(i), {std::format("{:04}", i), i < list.size() && list.is_array() ? display(list[i]) : "", dataValue(index, int(i))});
    } else if (page == Events) {
      grid->setHeaders(live() ? std::vector<std::string>{tr("ID"), tr("Event"), tr("Position"), tr("Page"), tr("Status")} : std::vector<std::string>{tr("Map ID"), tr("Map"), tr("Parent ID")});
      const auto& list = live() ? events : maps;
      int id = 0;
      if (list.is_array())
        for (const auto& event : list) {
          if (!event.is_object())
            continue;
          const auto name = display(field(event, "name")), number = display(field(event, "id"));
          if (live())
            add(id++, {number, name, display(field(event, "x")) + ", " + display(field(event, "y")), display(field(event, "page")),
                       tr(field(event, "erased") == true    ? "Erased"
                          : field(event, "running") == true ? "Running"
                                                            : "Idle")});
          else
            add(id++, {number, name, display(field(event, "parentId"))});
        }
    } else {
      grid->setHeaders({tr("Type"), tr("Message")});
      int id = 0;
      for (const auto& [type, text] : page == Console ? console : log)
        add(id++, {type, text});
    }
    changing = true;
    bool replace = reset || ids != newIds;
    if (replace) {
      grid->clearRows();
      ids = std::move(newIds);
      for (auto& row : rows)
        grid->addRow(std::move(row));
      auto found = std::ranges::find(ids, previous);
      if (!ids.empty())
        grid->setSelectedRow(found == ids.end() ? 0 : int(found - ids.begin()));
    } else
      for (size_t i = 0; i < rows.size(); ++i)
        for (size_t j = 0; j < rows[i].size(); ++j)
          if (grid->cellText(int(i), int(j)) != rows[i][j])
            grid->setCellText(int(i), int(j), std::move(rows[i][j]));
    if (page == Switches || page == Variables)
      for (int i = 0; i < int(ids.size()); ++i)
        debug::colorize(*grid, i, 2, page == Variables ? debug::variable(values[1], ids[i]) : Json(dataValue(0, ids[i]) == "ON"));
    changing = false;
    selection(reset || previous != selected() || !value->isFocused());
    dirty = false;
  }
#if ORE_GAME_DEBUGGER
  void refreshValues() {
    for (int i = 0; i < 2; ++i) {
      if (valuePending[i])
        continue;
      valuePending[i] =
          inspector.request("get", {{"path", i ? "$gameVariables._data" : "$gameSwitches._data"}, {"depth", 3}, {"maxItems", 100000}}, [this, i](const Json& result, std::string_view error) {
            valuePending[i] = false;
            if (!error.empty() || !result.is_array())
              values[i] = Json{};
            else
              values[i] = result;
            if (tab() == Switches + i)
              dirty = true;
          });
    }
    nextValues = Clock::now() + std::chrono::seconds(2);
  }
  void requestDump() {
    if (!live() || pendingDump)
      return;
    pendingDump = inspector.request("dump", {{"depth", 64}}, [this](const Json& result, std::string_view error) {
      pendingDump = false;
      tree->setDump(error.empty() ? result : Json{});
      if (!error.empty())
        append(log, "error", error);
    });
    if (!pendingDump)
      tree->setDump({});
  }
  void requestSelection() {
    const int id = map->selectedEvent(), mapId = map->mapId();
    if (!live() || id <= 0 || pendingSelection)
      return;
    pendingSelection = inspector.request("get", {{"path", std::format("$gameMap._events[{}]", id)}, {"depth", 3}}, [this, id, mapId](const Json& result, std::string_view error) {
      pendingSelection = false;
      if (mapId == map->mapId() && map->selectedEvent() == id)
        map->setSelection(id, error.empty() ? result : Json{});
    });
  }
  void refreshState() {
    if (!live())
      return;
    if (wide && !pendingMap) {
      pendingMap = inspector.evaluate(kMapScript, [this](const Json& data, std::string_view error) {
        pendingMap = false;
        if (error.empty() && data.is_object())
          map->setMap(data);
        else
          map->clear();
      });
      requestSelection();
    }
    if (!statePending)
      statePending = inspector.request("state", Json::object(), [this](const Json& result, std::string_view error) {
        statePending = false;
        if (!error.empty() || !result.is_object())
          return;
        if (field(state, "scene") != field(result, "scene"))
          nextValues = {};
        if (tab() == Overview || field(state, "player") != field(result, "player") || field(state, "mapId") != field(result, "mapId") || field(state, "scene") != field(result, "scene"))
          dirty = true;
        state = result;
        if (wide)
          updateOverview();
      });
    if (tab() == Events && !eventsPending)
      eventsPending = inspector.evaluate(eventSnapshot, [this](const Json& result, std::string_view error) {
        eventsPending = false;
        if (error.empty() && events != result) {
          events = result;
          dirty = true;
        }
      });
    nextState = Clock::now() + std::chrono::milliseconds(400);
  }
  void setupInspector() {
    tree->refreshRequested.connect([this] { requestDump(); });
    map->selectionChanged.connect([this](int) { requestSelection(); });
    map->passabilityRequested.connect([this](int id) {
      if (live())
        inspector.evaluate(kPassabilityScript, [this, id](const Json& data, std::string_view error) {
          if (error.empty() && map->mapId() == id)
            map->setPassability(data);
        });
    });
    auto editValue = [this](std::string path, Json value) {
      if (live())
        inspector.request("set", {{"path", path}, {"value", value}}, [this](const Json&, std::string_view error) {
          if (!error.empty())
            message(std::string(error));
          else {
            requestDump();
            requestSelection();
            refreshState();
          }
        });
    };
    tree->valueEdited.connect(editValue);
    map->valueEdited.connect(editValue);
    inspector.setReadyHandler([this] {
      tree->setLive(wide);
      message(tr("Connected to local play-test."));
      append(log, "ready", tr("Play-test connected"));
      labels();
      inspector.request("subscribe", {{"topics", {"switches", "variables", "selfSwitches", "state"}}});
      for (int i = 0; i < 2; ++i) {
        inspector.request("get", {{"path", i ? "$dataSystem.variables" : "$dataSystem.switches"}, {"depth", 1}, {"maxItems", 100000}}, [this, i](const Json& result, std::string_view error) {
          if (error.empty() && result.is_array()) {
            names[i] = result;
            dirty = true;
          }
        });
      }
      refreshState();
      refreshValues();
    });
    inspector.setConsoleHandler([this](std::string_view level, std::string_view line) { append(console, level, line); });
    inspector.setDisconnectHandler([this](std::string_view reason) {
      offline();
      append(log, "disconnect", reason);
      message(std::string(reason));
    });
    inspector.setEventHandler([this](std::string_view type, const Json& data) {
      append(log, type, display(data));
      if (type != "switch" && type != "variable")
        return;
      const auto& id = field(data, "id");
      if (!id.is_number_integer() || id <= 0 || id >= 100000 || !data.contains("value"))
        return;
      const int index = type == "variable";
      if (values[index].is_array()) {
        values[index][id.get<int>()] = field(data, "value");
        if (tab() == Switches + index)
          dirty = true;
      }
    });
  }
  void edit() {
    const int id = selected();
    const bool variable = tab() == Variables;
    if (id <= 0 || !live() || !apply->isEnabled())
      return;
    Json next;
    if (variable) {
      if (!debug::variable(values[1], id).is_number())
        return;
      next = debug::number(value->text());
      if (!next.is_number()) {
        message(tr("Enter a valid number."));
        return;
      }
    } else
      next = dataValue(0, id) != "ON";
    auto method = variable ? "$gameVariables.setValue" : "$gameSwitches.setValue";
    inspector.request("call", {{"path", method}, {"args", Json::array({id, next})}}, [this](const Json&, std::string_view error) {
      message(error.empty() ? tr("Value applied to the play-test.") : std::string(error));
      nextValues = {};
    });
  }
#endif
};

GameDebugPanel::GameDebugPanel()
: m(std::make_unique<Impl>()) {
  auto button = [&](const char* id) {
    auto* b = emplaceChild<PushButton>();
    b->setObjectName(id);
    return b;
  };
  m->portLabel = emplaceChild<Label>();
  m->port = emplaceChild<LineEdit>("9222");
  m->port->setObjectName("debugPort");
  m->connect = button("connect");
  m->refresh = button("refresh");
  m->status = emplaceChild<Label>();
  m->status->setObjectName("status");
  m->summary = emplaceChild<Label>();
  m->filter = emplaceChild<LineEdit>();
  m->filter->setObjectName("filter");
  m->tabs = emplaceChild<TabWidget>();
  m->tabs->setObjectName("debugTabs");
  m->tabs->setScrollButtonsVisible(true);
  for (auto* title : titles)
    m->tabs->addTab(title);
  m->grid = emplaceChild<TableView>();
  m->grid->setObjectName("data");
  m->heading = emplaceChild<Label>();
  m->mapHeading = emplaceChild<Label>();
  m->stateHeading = emplaceChild<Label>();
  m->overview = emplaceChild<TableView>();
  m->overview->setHeaders({"", ""});
  m->overview->setHeaderVisible(false);
  m->overview->setFirstColumnWidth(105);
  m->tree = emplaceChild<DebugState>();
  m->map = emplaceChild<DebugMap>();
  m->side = emplaceChild<TabWidget>();
  m->side->addTab("Switches");
  m->side->addTab("Variables");
  m->side->currentChanged.connect([this](int i) {
    if (m->wide)
      m->tabs->setCurrentIndex(i + Switches);
  });
  m->bottom = emplaceChild<TabWidget>();
  m->bottom->addTab("Console");
  m->bottom->addTab("Event Log");
  m->bottom->currentChanged.connect([this](int) { m->updateLog(); });
  m->output = emplaceChild<TableView>();
  m->output->setHeaders({"", ""});
  m->output->setHeaderVisible(false);
  m->output->setFirstColumnWidth(118);
  m->count = emplaceChild<Label>();
  m->follow = emplaceChild<CheckBox>();
  m->follow->setChecked(true);
  m->detail = emplaceChild<Label>();
  m->copy = button("copy");
  m->value = emplaceChild<LineEdit>();
  m->value->setObjectName("value");
  m->apply = button("apply");
  m->clear = button("clear");
  m->tabs->currentChanged.connect([this](int) {
    m->filter->setText("");
    m->rebuild(true);
  });
  m->filter->textChanged.connect([this](std::string_view) { m->rebuild(); });
  m->grid->rowSelected.connect([this](int) {
    if (!m->changing)
      m->selection(true);
  });
  m->connect->clicked.connect([this] {
    if (m->active())
      detach();
    else
      attach();
  });
  m->clear->clicked.connect([this] {
    if (m->wide) {
      (m->bottom->currentIndex() == 0 ? m->console : m->log).clear();
      m->updateLog();
      return;
    }
    (m->tab() == Console ? m->console : m->log).clear();
    m->rebuild(true);
  });
  m->copy->clicked.connect([this] { ClipboardManager::instance().setText(m->detail->text()); });
#if ORE_GAME_DEBUGGER
  m->setupInspector();
  m->refresh->clicked.connect([this] {
    if (m->wide)
      m->requestDump();
    m->refreshState();
    m->refreshValues();
  });
  m->apply->clicked.connect([this] { m->edit(); });
#endif
  m->language = translations().changed.connectScoped([this] {
    m->labels();
    m->rebuild();
  });
  m->offline();
}
GameDebugPanel::~GameDebugPanel() = default;
void GameDebugPanel::setProject(const std::filesystem::path& data) {
  detach();
  m->console.clear();
  m->log.clear();
  m->system = read(data / "System.json");
  m->maps = read(data / "MapInfos.json");
  m->port->setText(std::to_string(projectPort(data)));
  m->filter->setText("");
  m->offline();
}
void GameDebugPanel::attach(std::uint16_t port) {
  if (port)
    m->port->setText(std::to_string(port));
  detach();
#if ORE_GAME_DEBUGGER
  int number = asPort(m->port->text());
  if (!number) {
    m->message(tr("Enter a local port from 1 to 65535."));
    return;
  }
  if (m->inspector.start({.debugPort = static_cast<std::uint16_t>(number), .librarySource = std::string(ws::kOreInspectorScript)}))
    m->message(tr("Waiting for the local NW.js play-test…"));
  else
    m->message(m->inspector.lastError());
  m->labels();
#endif
}
void GameDebugPanel::detach() {
#if ORE_GAME_DEBUGGER
  m->inspector.stop();
#endif
  m->offline();
}
bool GameDebugPanel::isLive() const { return m->live(); }
void GameDebugPanel::poll() {
#if ORE_GAME_DEBUGGER
  const bool wasLive = m->live();
  m->inspector.poll();
  if (wasLive && !m->live() && m->active()) {
    m->offline();
    m->message(tr("Reloading the play-test…"));
  }
  if (m->live()) {
    const auto now = Clock::now();
    if (now >= m->nextState)
      m->refreshState();
    if (now >= m->nextValues)
      m->refreshValues();
  }
#endif
  if (m->wide)
    m->tree->poll();
  if (m->dirty)
    m->rebuild();
}
void GameDebugPanel::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  auto area = rect.inset(Margins::uniform(8));
  float x = area.x, y = area.y, w = area.width;
  m->portLabel->setGeometry({x, y, 80, 30});
  m->port->setGeometry({x + 84, y, 78, 30});
  m->connect->setGeometry({x + 168, y, 120, 30});
  m->refresh->setGeometry({x + 294, y, 96, 30});
  const bool wide = w >= 1100 && area.height >= 660;
  const bool changed = wide != m->wide;
  m->wide = wide;
  for (Widget* child : std::array<Widget*, 11>{m->overview, m->heading, m->tree, m->stateHeading, m->map, m->mapHeading, m->side, m->bottom, m->output, m->follow, m->count})
    child->setVisible(wide);
  m->tabs->setVisible(!wide);
  m->detail->setVisible(!wide);
  if (changed) {
    m->activePane = nullptr;
    m->tabs->setCurrentIndex(wide ? Switches + m->side->currentIndex() : Overview);
    m->tree->setLive(wide && m->live());
    m->updateLog();
    m->rebuild(true);
  }
  if (wide) {
    const float l = util::max(400.f, w * .30f), r = util::max(278.f, w * .23f), cx = x + l + 7, rx = area.right() - r, cw = rx - cx - 7;
    const float top = y + 38, h = (area.height - 46) * .73f, bot = top + h + 7, split = top + h * .42f;
    m->status->setGeometry({x + 398, y, 310, 30});
    m->summary->setGeometry({x + 710, y, w - 710, 30});
    m->heading->setGeometry({x, top, l, 24});
    m->overview->setGeometry({x, top + 25, l, split - top - 27});
    m->stateHeading->setGeometry({x, split, l, 25});
    m->tree->setGeometry({x, split + 26, l, top + h - split - 26});
    m->mapHeading->setGeometry({cx, top, cw, 24});
    m->map->setGeometry({cx, top + 26, cw, h - 26});
    m->side->setGeometry({rx, top, r, 30});
    m->filter->setGeometry({rx, top + 33, r, 28});
    m->grid->setGeometry({rx, top + 65, r, h - 102});
    m->copy->setGeometry({rx, top + h - 32, 84, 32});
    m->value->setGeometry({rx + 88, top + h - 32, r - 210, 32});
    m->apply->setGeometry({rx + r - 118, top + h - 32, 118, 32});
    m->bottom->setGeometry({x, bot, 300, 30});
    m->clear->setGeometry({x + 308, bot, 80, 30});
    m->follow->setGeometry({x + 400, bot, 125, 30});
    m->count->setGeometry({x + 530, bot, 170, 30});
    m->output->setGeometry({x, bot + 34, w, area.bottom() - bot - 34});
    return;
  }
  m->filter->setGeometry({x + 400, y, util::max(30.f, w - 400), 30});
  m->summary->setGeometry({x, y + 38, w, 26});
  m->tabs->setGeometry({x, y + 70, w, 32});
  m->grid->setGeometry({x, y + 108, w, util::max(22.f, area.height - 212)});
  m->detail->setGeometry({x, area.bottom() - 98, w, 26});
  m->status->setGeometry({x, area.bottom() - 28, w, 26});
  y = area.bottom() - 66;
  m->copy->setGeometry({x, y, 116, 32});
  m->clear->setGeometry({x + 122, y, 110, 32});
  m->value->setGeometry({x + 128, y, util::max(20.f, w - 278), 32});
  m->apply->setGeometry({area.right() - 144, y, 144, 32});
}
bool GameDebugPanel::handleEvent(const render::InputEvent& e) {
  using enum render::InputEventType;
  const Vec2 point{e.x, e.y};
  FocusChain focus(*this);
  if (e.type == MouseDown && e.button == 1)
    focus.handleEvent(e);
  if (m->wide) {
    if (e.type == MouseMove)
      m->pointer = point;
    if (e.type == MouseDown)
      m->activePane = m->tree->geometry().contains(point) ? static_cast<Widget*>(m->tree) : m->map->geometry().contains(point) ? static_cast<Widget*>(m->map) : nullptr;
    if (e.type == MouseMove) {
      m->tree->handleEvent(e);
      m->map->handleEvent(e);
    } else if (e.type == MouseWheel) {
      if (m->tree->geometry().contains(m->pointer))
        return m->tree->handleEvent(e);
      if (m->map->geometry().contains(m->pointer))
        return m->map->handleEvent(e);
      for (auto* view : {m->overview, m->output})
        if (view->geometry().contains(m->pointer))
          return view->handleWheel(e.y, m->pointer);
    } else if (m->activePane)
      return m->activePane == m->tree ? m->tree->handleEvent(e) : m->map->handleEvent(e);
    if (m->side->handleEvent(e) || m->bottom->handleEvent(e))
      return true;
    if (e.type == MouseDown && e.button == 1) {
      if (m->follow->geometry().contains(point)) {
        m->follow->click();
        return true;
      }
      for (auto* view : {m->overview, m->output})
        if (view->geometry().contains(point))
          return view->handleClick(point);
    }
  }
  if (!m->wide && m->tabs->handleEvent(e))
    return true;
  if (e.type == MouseMove) {
    m->pointer = point;
    m->grid->handleMouseMove(point);
    for (auto* item : focus.tabStops())
      item->setHovered(item->geometry().contains(point));
  }
  if (e.type == MouseWheel)
    return m->grid->handleWheel(e.y, m->pointer);
  if (e.type == MouseDown && e.button == 1) {
    auto* item = focus.current();
    if (!item || !item->geometry().contains(point))
      return false;
    if (auto* button = dynamic_cast<PushButton*>(item))
      button->click();
    else if (item == m->grid) {
      m->grid->handleClick(point);
      if (e.clicks >= 2 && m->tab() == Switches && m->grid->rowAt(point) >= 0)
        m->apply->click();
    }
    return true;
  }
  auto* current = focus.current();
  if (e.type == FocusLost && current) {
    current->setFocused(false);
    return false;
  }
  if (auto* field = dynamic_cast<LineEdit*>(current)) {
    auto text = std::string(field->text());
    if (e.type == TextInput)
      text += e.text;
    else if (e.type == KeyCopy || e.type == KeyCut) {
      if (!ClipboardManager::instance().setText(text) || e.type == KeyCopy)
        return true;
      text.clear();
    } else if (e.type == KeyPaste)
      text += ClipboardManager::instance().text().value_or("");
    else if (e.type == KeyBackspace && !text.empty()) {
      auto i = text.size() - 1;
      while (i && (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80)
        --i;
      text.resize(i);
    } else if (e.type == KeyDelete)
      text.clear();
    else if (e.type == KeyEnter) {
      if (field == m->port)
        attach();
      if (field == m->value)
        m->apply->click();
      return true;
    } else
      return focus.handleEvent(e);
    field->setText(std::move(text));
    return true;
  }
  if (current == m->grid) {
    if (e.type == KeyCopy) {
      m->copy->click();
      return true;
    }
    if (e.type == KeyEnter && m->tab() == Switches) {
      m->apply->click();
      return true;
    }
  }
  return focus.handleEvent(e);
}
GameDebug::GameDebug(dock::WindowManager& windows)
: m_window(windows, tr("Game Debugger"), 1440, 900)
, m_action(tr("Game Debugger")) {
  m_action.triggered.connect([this](bool) { open(); });
  m_translation = translations().changed.connectScoped([this] { m_action.setText(tr("Game Debugger")); });
}
bool GameDebug::open(std::uint16_t port) {
  const bool wasOpen = isOpen();
  if (!m_window.open())
    return false;
  if (!wasOpen || port)
    m_panel.attach(port);
  return true;
}
void GameDebug::update(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  m_panel.poll();
  m_window.update(renderer, theme, m_panel);
  if (!isOpen())
    m_panel.detach();
}
} // namespace editor
