#include "Editor/Debug/GameDebug.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Editor/Debug/DebugForm.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Debug/GameDebugPanel.ui.hpp"
#endif
#include "Editor/App/Translation.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Debug/DebugMap.hpp"
#include "Editor/Debug/DebugState.hpp"
#include "Editor/Debug/DebugValue.hpp"
#include "Editor/Debug/GameDebugController.hpp"
#include "Editor/Scripting/Preview/PreviewGameState.hpp"
#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "glacier/core/ClipboardManager.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <utility>
#if ORE_GAME_DEBUGGER
#include "Editor/Debug/GameInspector.hpp"
#include "OreInspectorScript.hpp"
#endif
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <deque>
#include <format>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <string>

namespace editor {
namespace {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;

using Tab = debug::GameDebugController::Tab;
using enum Tab;

constexpr std::size_t MAX_LOG_LINES = 500;
constexpr std::size_t MAX_LOG_LINE_BYTES = 4096;
constexpr std::array TITLES{trNoop("Overview"), trNoop("Switches"), trNoop("Variables"), trNoop("Map Events"), trNoop("Console"), trNoop("Event Log")};

Json read(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return {};
  }

  auto json = Json::parse(file, nullptr, false);
  return json.is_discarded() ? Json{} : json;
}

template <class Value>
const Value& field(const Value& object, const char* key) {
  static const Value empty;
  const auto it = object.find(key);
  return it == object.end() ? empty : *it;
}

std::string eventStatus(const Json& event) {
  if (field(event, "erased") == true) {
    return glacier::tr("Erased");
  }

  return field(event, "running") == true ? glacier::tr("Running") : glacier::tr("Idle");
}

template <class Value>
std::string display(const Value& value) {
  if (value.is_string()) {
    return value.template get<std::string>();
  }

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
    if (int p = asPort(std::string_view(args).substr(start, args.find_first_not_of("0123456789", start) - start))) {
      return p;
    }
  }

  return 9222;
}

bool matches(std::string_view text, std::string_view term) {
  return term.empty() || std::search(text.begin(), text.end(), term.begin(), term.end(), [](unsigned char a, unsigned char b) {
                           return std::tolower(a) == std::tolower(b);
                         }) != text.end();
}
#if ORE_GAME_DEBUGGER
constexpr const char* MAP_SCRIPT = R"JS((function () {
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
constexpr const char* PASSABILITY_SCRIPT = R"JS((function () {
  if (typeof $gameMap === "undefined" || !$gameMap || !$dataMap) return null;
  var w = $gameMap.width(), h = $gameMap.height(), tiles = "";
  for (var y = 0; y < h; y++) for (var x = 0; x < w; x++) {
    var p = $gameMap.isPassable(x, y, 2) || $gameMap.isPassable(x, y, 4) || $gameMap.isPassable(x, y, 6) || $gameMap.isPassable(x, y, 8);
    tiles += p ? "." : "#";
  }
  return { mapId: $gameMap.mapId(), tiles: tiles };
})())JS";

// Request only the fields displayed in the event list. The full map includes tiles and command lists.
constexpr std::string_view EVENT_SNAPSHOT = R"JS((function(){
 if(typeof $gameMap==="undefined" || !$gameMap || !$gameMap.mapId())return [];
 var interpreter=$gameMap._interpreter;
 var rows=$gameMap.events().map(function(e){
   var data=e.event();
   var running=(e._interpreter && e._interpreter.isRunning()) ||
     (interpreter && interpreter.isRunning() && interpreter.eventId()===e.eventId());
   return {id:e.eventId(),name:data?data.name:"",x:e.x,y:e.y,page:e._pageIndex+1,
           running:!!running,erased:!!e._erased};
 });
 return {mapId:$gameMap.mapId(),events:rows};
})())JS";
#endif
} // namespace

struct GameDebugPanel::Impl {
  explicit Impl(glacier::Widget& owner)
  : form(owner) {}

  debug::DebugForm form;
  glacier::Widget* connection{};
  glacier::Label* status{};
  glacier::Label* summary{};
  glacier::Label* detail{};
  glacier::LineEdit* port{};
  glacier::LineEdit* filter{};
  glacier::LineEdit* value{};
  glacier::PushButton* connect{};
  glacier::PushButton* refresh{};
  glacier::PushButton* apply{};
  glacier::PushButton* clear{};
  glacier::PushButton* copy{};
  glacier::TabWidget* tabs{};
  glacier::TableView* grid{};
  glacier::TableView* overview{};
  glacier::TableView* output{};
  glacier::TabWidget* side{};
  glacier::TabWidget* bottom{};
  glacier::Label* heading{};
  glacier::Label* stateHeading{};
  glacier::Label* mapHeading{};
  glacier::Label* count{};
  glacier::CheckBox* follow{};
  DebugMap* map{};
  DebugState* tree{};
  glacier::Widget* activePane{};
  bool wide{};
  bool pendingMap{};
  bool pendingSelection{};
  bool pendingDump{};

  void updateLog(bool preserve = false, bool dropped = false) {
    if (!wide) {
      return;
    }

    const auto& lines = bottom->currentIndex() == 0 ? console : log;
    const int first = output->firstVisibleRow();
    const int previous = output->selectedRow();
    output->clearRows();
    for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
      output->addRow({it->first, it->second});
    }

    count->setText(glacier::trFormat("{} lines", lines.size()));
    if (follow->isChecked() && !lines.empty()) {
      output->setSelectedRow(output->rowCount() - 1);
    } else if (preserve) {
      const int offset = dropped ? 1 : 0;
      const int top = std::max(0, first - offset);
      output->setSelectedRow(std::max(-1, previous - offset));
      output->scrollToRow(top);
      output->scrollToRow(std::min(output->rowCount() - 1, top + output->visibleRowCount() - 1));
    }
  }

  void updateOverview() {
    overview->clearRows();
    auto row = [this](const char* name, std::string text) {
      overview->addRow({glacier::tr(name), std::move(text)});
    };

    if (!live()) {
      row(trNoop("Game"), display(systemField("gameTitle")));
      row(trNoop("Start map"), display(systemField("startMapId")));
      return;
    }

    const auto& player = field(game->summary, "player");
    row(trNoop("Scene"), display(field(game->summary, "scene")));
    row(trNoop("Map"), display(field(game->summary, "mapId")));
    row(trNoop("Player"), std::format("{}, {}", display(field(player, "x")), display(field(player, "y"))));
    row(trNoop("Gold"), display(field(game->summary, "gold")));
    row(trNoop("Play time"), glacier::trFormat("{} s", display(field(game->summary, "playtime"))));
    row(trNoop("Frame"), display(field(game->summary, "frameCount")));
    const auto& party = field(game->summary, "party");
    if (party.is_array()) {
      for (const auto& actor : party) {
        overview->addRow({display(field(actor, "name")), glacier::trFormat("Lv {}    HP {}    MP {}", display(field(actor, "level")), display(field(actor, "hp")), display(field(actor, "mp")))});
      }
    }
  }

  glacier::Vec2 pointer{};
  rpgm::DatabaseDocuments::Input system;
  rpgm::DatabaseDocuments::Input maps;
  std::shared_ptr<PreviewGameState> game = std::make_shared<PreviewGameState>();
  Json events;
  std::array<rpgm::DatabaseDocuments::Json, 2> liveNames;
  using Lines = std::deque<std::pair<std::string, std::string>>;
  Lines console;
  Lines log;
  std::vector<int> ids;
  bool dirty = true;
  bool changing = false;
  glacier::ScopedConnection language;
#if ORE_GAME_DEBUGGER
  ws::GameInspector inspector;
  Clock::time_point nextState{};
  Clock::time_point nextValues{};
  bool statePending{};
  bool eventsPending{};
  std::array<bool, 2> valuePending{};
#endif

  debug::GameDebugController controller;

  [[nodiscard]] Tab tab() const {
    return controller.tab();
  }

  [[nodiscard]] const rpgm::DatabaseDocuments::Json& systemField(const char* key) const {
    static const rpgm::DatabaseDocuments::Json empty;
    return system != nullptr ? field(system->value(), key) : empty;
  }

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

  void message(std::string text) {
    status->setText(std::move(text));
  }

  void append(Lines& lines, std::string_view kind, std::string_view text) {
    lines.emplace_front(kind, text.substr(0, MAX_LOG_LINE_BYTES));
    const bool dropped = lines.size() > MAX_LOG_LINES;
    if (dropped) {
      lines.pop_back();
    }

    if (wide && ((bottom->currentIndex() == 0) == (&lines == &console))) {
      updateLog(true, dropped);
    }

    if ((&lines == &console && tab() == Console) || (&lines == &log && tab() == Log)) {
      dirty = true;
    }
  }

  void labels() {
    side->setTabText(0, glacier::tr("Switches"));
    side->setTabText(1, glacier::tr("Variables"));
    bottom->setTabText(0, glacier::tr("Console"));
    bottom->setTabText(1, glacier::tr("Event Log"));
    connect->setText(active() ? glacier::tr("Detach") : glacier::tr("Attach"));
    port->setEnabled(!active());
    refresh->setEnabled(live());
    filter->setPlaceholderText(glacier::tr("Filter rows"));
    value->setPlaceholderText(glacier::tr("Number"));
    for (size_t i = 0; i < std::size(TITLES); ++i) {
      tabs->setTabText(static_cast<int>(i), glacier::tr(static_cast<Tab>(i) == Events && !live() ? trNoop("Maps") : TITLES.at(i)));
    }
#if !ORE_GAME_DEBUGGER
    connect->setEnabled(false);
    port->setEnabled(false);
#endif
    dirty = true;
  }

  void offline() {
    controller.cancelPress();
    controller.resetRefresh();
    game = std::make_shared<PreviewGameState>();
    events = Json{};
    pendingMap = pendingSelection = pendingDump = false;
    tree->setLive(false);
    map->clear();
    liveNames = {};
#if ORE_GAME_DEBUGGER
    statePending = eventsPending = false;
    valuePending = {};
    message(glacier::tr("Project data only. Connect to a local play-test to edit values."));
#else
    message(tr("Project data only. This build has no live inspector."));
#endif
    labels();
    rebuild(true);
  }

  struct Property {
    int id;
    std::string path;
    Json scalar;
    bool nested;
    size_t end{};
  };

  glacier::TreeView* properties{};
  std::vector<Property> entries;
  std::vector<size_t> visible;
  std::set<std::string> expanded;
  bool modified{};

  bool propertyPage() const {
    return tab() == Switches || tab() == Variables;
  }

  const Property* property() const {
    const int row = properties->selectedRow();
    return row >= 0 && row < int(visible.size()) ? &entries[visible[row]] : nullptr;
  }

  void indexProperties() {
    visible.clear();
    for (size_t i = 0; i < entries.size();) {
      visible.push_back(i);
      const auto& entry = entries[i];
      i = expanded.contains(entry.path) ? i + 1 : entry.end;
    }
  }

  void addProperty(glacier::TreeNode& node, int id, const std::string& path, const std::string& name, const Json& v, bool nested) {
    const auto index = entries.size();
    entries.push_back({id, path, debug::editable(v) ? v : Json{}, nested});
    node.expanded = expanded.contains(path);
    const bool object = v.is_object() && !v.contains("__type") && !v.contains("__ref");
    std::string text;
    if (v.is_array()) {
      text = glacier::trFormat("Array({})", v.size());
    } else if (object) {
      text = v.contains("__class") ? display(field(v, "__class")) : glacier::trFormat("Object({})", v.size());
    } else if (v.is_object()) {
      text = display(field(v, v.contains("__ref") ? "__ref" : "__type"));
    } else if (!nested && v.is_null()) {
      text = "—";
    } else if (!nested && tab() == Switches && v.is_boolean()) {
      text = v == true ? glacier::tr("ON") : glacier::tr("OFF");
    } else {
      text = v.dump(-1, ' ', false, Json::error_handler_t::replace);
    }

    node.columns = {name, std::move(text)};
    node.columnColors = {std::nullopt, debug::color(v)};
    if (!object && !v.is_array()) {
      entries[index].end = entries.size();
      return;
    }

    for (const auto& [key, child] : v.items()) {
      if (key == "__class") {
        continue;
      }

      const auto label = v.is_array() ? "[" + key + "]" : key;
      const auto suffix = v.is_array() ? label : "[" + Json(key).dump() + "]";
      addProperty(node.children.emplace_back(), id, path + suffix, label, child, true);
    }

    entries[index].end = entries.size();
  }

  void rebuildProperties(bool reset) {
    const auto previous = reset || !property() ? std::string{} : property()->path;
    const int first = reset ? 0 : properties->firstVisibleRow();
    changing = true;
    properties->clear();
    properties->setHeaders({glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Value")});
    entries.clear();
    const int index = tab() == Variables ? 1 : 0;
    const auto& remote = liveNames.at(static_cast<std::size_t>(index));
    const auto& labels = remote.is_array() ? remote : systemField(index == 0 ? "switches" : "variables");
    const auto& data = game->values[index];
    const size_t count = glacier::util::max(labels.is_array() ? labels.size() : size_t{}, data.is_array() ? data.size() : size_t{});
    for (size_t i = 1; i < count; ++i) {
      const auto id = std::format("{:04}", i);
      const auto name = labels.is_array() && i < labels.size() ? display(labels[i]) : std::string{};
      Json v;
      if (data.is_array()) {
        if (index == 1) {
          v = debug::variable(data, int(i));
        } else if (i >= data.size() || data[i].is_null() || field(data[i], "__type") == "undefined") {
          v = false;
        } else {
          v = data[i];
        }
      }

      const auto term = filter->text();
      if (!matches(id, term) && !matches(name, term) && !matches(display(v), term) && !(v.is_boolean() && matches(v == true ? glacier::tr("ON") : glacier::tr("OFF"), term))) {
        continue;
      }

      const auto path = std::format("{}._data[{}]", index ? "$gameVariables" : "$gameSwitches", i);
      addProperty(properties->addRootItem(id), int(i), path, name, v, false);
    }

    indexProperties();
    if (!visible.empty()) {
      const auto it = std::ranges::find_if(visible, [&](size_t i) {
        return entries[i].path == previous;
      });

      properties->setSelectedRow(it == visible.end() ? 0 : int(it - visible.begin()));
      const int top = it == visible.end() ? 0 : first;
      properties->scrollToRow(top);
      properties->scrollToRow(glacier::util::min(int(visible.size()) - 1, top + properties->visibleRowCount() - 1));
    }

    changing = false;
    selection(!property() || previous != property()->path || !modified);
  }

  int selected() const {
    if (propertyPage()) {
      return property() ? property()->id : -1;
    }

    int row = grid->selectedRow();
    return row >= 0 && row < int(ids.size()) ? ids[row] : -1;
  }

  void selection(bool reset) {
    const int id = selected();
    const auto* entry = propertyPage() ? property() : nullptr;
    const bool editable = live() && entry && (entry->nested ? debug::editable(entry->scalar) : tab() == Switches ? entry->scalar.is_boolean() : entry->scalar.is_number());
    const bool toggle = editable && entry->scalar.is_boolean();
    apply->setVisible(propertyPage());
    apply->setEnabled(editable);
    apply->setText(tab() == Switches ? glacier::tr("Toggle switch") : toggle ? glacier::tr("Toggle") : glacier::tr("Set variable"));
    value->setVisible(tab() == Variables || (editable && !toggle));
    value->setEnabled(editable && !toggle);
    clear->setVisible(wide || tab() == Console || tab() == Log);
    copy->setEnabled(id >= 0);
    if (reset || !value->isEnabled()) {
      value->setText(editable && !toggle ? display(entry->scalar) : "");
      modified = false;
    }

    std::string text;
    if (entry) {
      text = entry->path + "   " + std::string(properties->cellText(properties->selectedRow(), 1)) + "   " + std::string(properties->cellText(properties->selectedRow(), 2));
    } else if (id >= 0) {
      for (int col = 0; col < grid->columnCount(); ++col) {
        if (col) {
          text += "   ";
        }

        text += grid->cellText(grid->selectedRow(), col);
      }
    }

    detail->setText(text);
  }

  void rebuild(bool reset = false) {
    const int previous = reset ? -1 : selected();
    const auto& player = field(game->summary, "player");
    auto title = live() ? display(field(game->summary, "title")) : display(systemField("gameTitle"));
    if (live()) {
      title += std::format("    {}    {} {}    ({}, {})", display(field(game->summary, "scene")), glacier::tr("Map"), display(field(game->summary, "mapId")), display(field(player, "x")),
                           display(field(player, "y")));
    }

    summary->setText(title);
    if (wide) {
      updateOverview();
    }

    grid->setVisible(!propertyPage());
    properties->setVisible(propertyPage());
    if (propertyPage()) {
      rebuildProperties(reset);
      dirty = false;
      return;
    }

    std::vector<int> newIds;
    std::vector<std::vector<std::string>> rows;
    auto add = [&](int id, std::vector<std::string> row) {
      if (!std::ranges::any_of(row, [&](const std::string& cell) {
            return matches(cell, filter->text());
          })) {
        return;
      }

      newIds.push_back(id);
      rows.push_back(std::move(row));
    };

    grid->setFirstColumnWidth(wide ? 62 : 100);
    const auto page = tab();
    if (page == Overview) {
      grid->setHeaders({glacier::tr("Property"), glacier::tr("Value")});
      grid->setFirstColumnWidth(190);
      if (live()) {
        int id = 0;
        for (auto [key, label] : {std::pair{"engine", trNoop("Engine")},
                                  {"version", trNoop("Version")},
                                  {"scene", trNoop("Scene")},
                                  {"frameCount", trNoop("Frame")},
                                  {"mapId", trNoop("Map ID")},
                                  {"playtime", trNoop("Seconds played")},
                                  {"gold", trNoop("Gold")}}) {
          add(id++, {glacier::tr(label), display(field(game->summary, key))});
        }

        add(id++, {glacier::tr("Player"), display(player)});
        const auto& party = field(game->summary, "party");
        if (party.is_array()) {
          for (const auto& actor : party) {
            add(id++, {display(field(actor, "name")), glacier::trFormat("Level {}    HP {}    MP {}", display(field(actor, "level")), display(field(actor, "hp")), display(field(actor, "mp")))});
          }
        }
      } else {
        int id = 0;
        for (auto [key, label] : {std::pair{"gameTitle", trNoop("Game title")},
                                  {"startMapId", trNoop("Start map")},
                                  {"startX", trNoop("Start X")},
                                  {"startY", trNoop("Start Y")},
                                  {"currencyUnit", trNoop("Currency")},
                                  {"partyMembers", trNoop("Starting party")}}) {
          add(id++, {glacier::tr(label), display(systemField(key))});
        }
      }
    } else if (page == Events) {
      grid->setHeaders(live() ? std::vector<std::string>{glacier::tr("ID"), glacier::tr("Event"), glacier::tr("Position"), glacier::tr("Page"), glacier::tr("Status")}
                              : std::vector<std::string>{glacier::tr("Map ID"), glacier::tr("Map"), glacier::tr("Parent ID")});
      int id = 0;
      if (!live()) {
        if (maps != nullptr && maps->value().is_array()) {
          for (const auto& entry : maps->value()) {
            if (entry.is_object()) {
              add(id++, {display(field(entry, "id")), display(field(entry, "name")), display(field(entry, "parentId"))});
            }
          }
        }
      } else if (events.is_array()) {
        for (const auto& event : events) {
          if (!event.is_object()) {
            continue;
          }

          const auto name = display(field(event, "name"));
          const auto number = display(field(event, "id"));
          const auto position = display(field(event, "x")) + ", " + display(field(event, "y"));
          add(id++, {number, name, position, display(field(event, "page")), eventStatus(event)});
        }
      }
    } else {
      grid->setHeaders({glacier::tr("Type"), glacier::tr("Message")});
      int id = 0;
      for (const auto& [type, text] : page == Console ? console : log) {
        add(id++, {type, text});
      }
    }

    changing = true;
    bool replace = reset || ids != newIds;
    if (replace) {
      grid->clearRows();
      ids = std::move(newIds);
      for (auto& row : rows) {
        grid->addRow(std::move(row));
      }

      auto found = std::ranges::find(ids, previous);
      if (!ids.empty()) {
        grid->setSelectedRow(found == ids.end() ? 0 : int(found - ids.begin()));
      }
    } else {
      for (size_t i = 0; i < rows.size(); ++i) {
        for (size_t j = 0; j < rows[i].size(); ++j) {
          if (grid->cellText(int(i), int(j)) != rows[i][j]) {
            grid->setCellText(int(i), int(j), std::move(rows[i][j]));
          }
        }
      }
    }

    changing = false;
    selection(reset || previous != selected() || !value->isFocused());
    dirty = false;
  }
#if ORE_GAME_DEBUGGER
  void refreshValues() {
    for (int i = 0; i < 2; ++i) {
      if (valuePending[i]) {
        continue;
      }

      valuePending[i] =
          inspector.request("get", {{"path", i ? "$gameVariables._data" : "$gameSwitches._data"}, {"depth", 16}, {"maxItems", 100000}}, [this, i](const Json& result, std::string_view error) {
            valuePending[i] = false;
            if (!error.empty() || !result.is_array()) {
              game->values[i] = Json{};
            } else {
              game->values[i] = result;
            }

            if (tab() == debug::GameDebugController::propertyTab(i)) {
              dirty = true;
            }
          });
    }

    nextValues = Clock::now() + std::chrono::seconds(2);
  }

  void requestDump() {
    if (!live() || pendingDump) {
      return;
    }

    pendingDump = inspector.request("dump", {{"depth", 64}}, [this](const Json& result, std::string_view error) {
      pendingDump = false;
      tree->setDump(error.empty() ? result : Json{});
      if (!error.empty()) {
        append(log, "error", error);
      }
    });

    if (!pendingDump) {
      tree->setDump({});
    }
  }

  void requestSelection() {
    const int id = map->selectedEvent();
    const int mapId = map->mapId();
    if (!live() || id <= 0 || pendingSelection) {
      return;
    }

    pendingSelection = inspector.request("get", {{"path", std::format("$gameMap._events[{}]", id)}, {"depth", 3}}, [this, id, mapId](const Json& result, std::string_view error) {
      pendingSelection = false;
      if (mapId == map->mapId() && map->selectedEvent() == id) {
        map->setSelection(id, error.empty() ? result : Json{});
      }
    });
  }

  void refreshState() {
    if (!live()) {
      return;
    }

    const std::weak_ptr<PreviewGameState> observed = game;
    if (wide && !pendingMap) {
      pendingMap = inspector.evaluate(MAP_SCRIPT, [this, observed](const Json& data, std::string_view error) {
        if (observed.lock() != game || !live()) {
          return;
        }

        pendingMap = false;
        if (error.empty() && data.is_object()) {
          game->captureEvents(data);
          map->setMap(data);
        } else {
          game->events.clear();
          map->clear();
        }
      });

      requestSelection();
    }

    if (!statePending) {
      statePending = inspector.request("state", Json::object(), [this, observed](const Json& result, std::string_view error) {
        if (observed.lock() != game || !live()) {
          return;
        }

        statePending = false;
        if (!error.empty() || !result.is_object()) {
          return;
        }

        if (field(game->summary, "scene") != field(result, "scene")) {
          nextValues = {};
        }

        if (tab() == Overview || field(game->summary, "player") != field(result, "player") || field(game->summary, "mapId") != field(result, "mapId") ||
            field(game->summary, "scene") != field(result, "scene")) {
          dirty = true;
        }

        if (game->eventMap != field(result, "mapId")) {
          game->events.clear();
        }

        game->summary = result;
        ScriptPreview::observe(game);
        if (wide) {
          updateOverview();
        }
      });
    }

    if ((!wide || tab() == Events) && !eventsPending) {
      eventsPending = inspector.evaluate(EVENT_SNAPSHOT, [this, observed](const Json& result, std::string_view error) {
        if (observed.lock() != game || !live()) {
          return;
        }

        eventsPending = false;
        if (!error.empty()) {
          game->events.clear();
          return;
        }

        game->captureEvents(result);
        const auto& rows = field(result, "events");
        if (events != rows) {
          events = rows;
          dirty = true;
        }
      });
    }

    nextState = Clock::now() + std::chrono::milliseconds(400);
  }

  void setupInspector() {
    tree->refreshRequested.connect([this] {
      requestDump();
    });

    map->selectionChanged.connect([this](int) {
      requestSelection();
    });

    map->passabilityRequested.connect([this](int id) {
      if (live()) {
        inspector.evaluate(PASSABILITY_SCRIPT, [this, id](const Json& data, std::string_view error) {
          if (error.empty() && map->mapId() == id) {
            map->setPassability(data);
          }
        });
      }
    });

    auto editValue = [this](std::string path, Json value) {
      if (live()) {
        inspector.request("set", {{"path", path}, {"value", value}}, [this](const Json&, std::string_view error) {
          if (!error.empty()) {
            message(std::string(error));
          } else {
            requestDump();
            requestSelection();
            refreshState();
          }
        });
      }
    };

    tree->valueEdited.connect(editValue);
    map->valueEdited.connect(editValue);
    inspector.setReadyHandler([this] {
      tree->setLive(wide);
      message(glacier::tr("Connected to local play-test."));
      append(log, "ready", glacier::tr("Play-test connected"));
      labels();
      inspector.request("subscribe", {{"topics", {"switches", "variables", "selfSwitches", "state"}}});
      for (int i = 0; i < 2; ++i) {
        inspector.request("get", {{"path", i ? "$dataSystem.variables" : "$dataSystem.switches"}, {"depth", 1}, {"maxItems", 100000}}, [this, i](const Json& result, std::string_view error) {
          if (error.empty() && result.is_array()) {
            liveNames.at(static_cast<std::size_t>(i)) = result;
            dirty = true;
          }
        });
      }

      refreshState();
      refreshValues();
    });

    inspector.setConsoleHandler([this](std::string_view level, std::string_view line) {
      append(console, level, line);
    });

    inspector.setDisconnectHandler([this](std::string_view reason) {
      offline();
      append(log, "disconnect", reason);
      message(std::string(reason));
    });

    inspector.setEventHandler([this](std::string_view type, const Json& data) {
      append(log, type, display(data));
      if (type != "switch" && type != "variable") {
        return;
      }

      const auto& id = field(data, "id");
      if (!id.is_number_integer() || id <= 0 || id >= 100000 || !data.contains("value")) {
        return;
      }

      const int index = type == "variable";
      if (game->values[index].is_array()) {
        game->values[index][id.get<int>()] = field(data, "value");
        if (tab() == debug::GameDebugController::propertyTab(index)) {
          dirty = true;
        }
      }
    });
  }

  void edit() {
    const auto* entry = property();
    if (!entry || !propertyPage() || !live() || !apply->isEnabled()) {
      return;
    }

    const auto next = debug::edited(entry->scalar, value->text());
    if (next.is_null()) {
      message(glacier::tr("Enter a valid number."));
      return;
    }

    auto done = [this](const Json&, std::string_view error) {
      message(error.empty() ? glacier::tr("Value applied to the play-test.") : std::string(error));
      nextValues = {};
    };

    modified = false;
    if (entry->nested) {
      inspector.request("set", {{"path", entry->path}, {"value", next}}, done);
    } else {
      const auto method = tab() == Variables ? "$gameVariables.setValue" : "$gameSwitches.setValue";
      inspector.request("call", {{"path", method}, {"args", Json::array({entry->id, next})}}, done);
    }
  }
#endif
};

GameDebugPanel::GameDebugPanel()
: m(std::make_unique<Impl>(*this)) {
  auto& form = m->form;
  form.factory().registerType<DebugMap>("DebugMap");
  form.factory().registerType<DebugState>("DebugState");
#if ORE_COMPILE_LAYOUTS
  form.load(glacier::generated::GAME_DEBUG_PANEL);
#else
  form.load(":/assets/layouts/GameDebugPanel.json");
#endif

  m->connection = form.get<glacier::Widget>("connection");
  m->port = form.get<glacier::LineEdit>("debugPort");
  m->connect = form.get<glacier::PushButton>("connect");
  m->refresh = form.get<glacier::PushButton>("refresh");
  m->status = form.get<glacier::Label>("status");
  m->summary = form.get<glacier::Label>("summary");
  m->filter = form.get<glacier::LineEdit>("filter");
  m->tabs = form.get<glacier::TabWidget>("debugTabs");
  m->tabs->setScrollButtonsVisible(true);
  for (auto* title : TITLES) {
    m->tabs->addTab(glacier::tr(title));
  }

  m->grid = form.get<glacier::TableView>("data");
  m->properties = form.get<glacier::TreeView>("properties");
  m->properties->setBranchLines(glacier::TreeView::BranchLines::Solid);
  m->properties->setBranchRadius(3.f);
  m->properties->setHeaders({glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Value")});
  m->heading = form.get<glacier::Label>("heading");
  m->mapHeading = form.get<glacier::Label>("mapHeading");
  m->stateHeading = form.get<glacier::Label>("stateHeading");
  m->overview = form.get<glacier::TableView>("overview");
  m->overview->setHeaders({"", ""});
  m->overview->setHeaderVisible(false);
  m->overview->setFirstColumnWidth(105);
  m->tree = form.get<DebugState>("statePanel");
  m->map = form.get<DebugMap>("mapPanel");
  m->side = form.get<glacier::TabWidget>("side");
  m->side->addTab(glacier::tr("Switches"));
  m->side->addTab(glacier::tr("Variables"));
  m->side->currentChanged.connect([this](int i) {
    if (m->wide) {
      m->controller.selectProperty(i);
    }
  });

  m->bottom = form.get<glacier::TabWidget>("bottom");
  m->bottom->addTab(glacier::tr("Console"));
  m->bottom->addTab(glacier::tr("Event Log"));
  m->bottom->currentChanged.connect([this](int) {
    m->updateLog();
  });

  m->output = form.get<glacier::TableView>("output");
  m->output->setHeaders({"", ""});
  m->output->setHeaderVisible(false);
  m->output->setFirstColumnWidth(118);
  m->count = form.get<glacier::Label>("count");
  m->follow = form.get<glacier::CheckBox>("follow");
  m->detail = form.get<glacier::Label>("detail");
  m->copy = form.get<glacier::PushButton>("copy");
  m->value = form.get<glacier::LineEdit>("value");
  m->apply = form.get<glacier::PushButton>("apply");
  m->clear = form.get<glacier::PushButton>("clear");
  m->controller.bind(*m->tabs, *m->side, *m->bottom, {m->connect, m->refresh, m->clear, m->copy, m->apply, m->follow});
  m->follow->toggled.connect([this](bool enabled) {
    if (enabled && m->output->rowCount() > 0) {
      m->output->setSelectedRow(m->output->rowCount() - 1);
    }
  });

  m->tabs->currentChanged.connect([this](int) {
    m->controller.cancelPress();
    m->filter->setText("");
    m->rebuild(true);
  });

  m->filter->textChanged.connect([this](std::string_view) {
    m->rebuild();
  });

  m->value->textChanged.connect([this](auto) {
    m->modified = true;
  });

  m->properties->selectionChanged.connect([this](int) {
    if (!m->changing) {
      m->selection(true);
    }
  });

  m->properties->expansionChanged.connect([this](int row, bool open) {
    if (m->changing || row < 0 || row >= int(m->visible.size())) {
      return;
    }

    const auto& path = m->entries[m->visible[row]].path;
    if (open) {
      m->expanded.insert(path);
    } else {
      m->expanded.erase(path);
    }

    m->indexProperties();
    m->selection(true);
  });

  m->grid->rowSelected.connect([this](int) {
    if (!m->changing) {
      m->selection(true);
    }
  });

  m->connect->clicked.connect([this] {
    if (m->active()) {
      detach();
    } else {
      attach();
    }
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

  m->copy->clicked.connect([this] {
    glacier::ClipboardManager::instance().setText(m->detail->text());
  });
#if ORE_GAME_DEBUGGER
  m->setupInspector();
  m->refresh->clicked.connect([this] {
    m->controller.requestRefresh();
  });

  m->apply->clicked.connect([this] {
    m->edit();
  });
#endif
  m->language = glacier::translations().changed.connectScoped([this] {
    m->labels();
    m->updateLog();
    m->rebuild();
  });

  m->offline();
  form.arrange([this](const glacier::Rect& rect) {
    auto area = rect.inset(glacier::Margins::uniform(8));
    const float x = area.x;
    float y = area.y;
    const float w = area.width;
    m->connection->setGeometry({x, y, 390, 30});
    const bool wide = w >= 1100 && area.height >= 660;
    const bool changed = wide != m->wide;
    m->wide = wide;
    for (glacier::Widget* child : std::array<glacier::Widget*, 11>{m->overview, m->heading, m->tree, m->stateHeading, m->map, m->mapHeading, m->side, m->bottom, m->output, m->follow, m->count}) {
      child->setVisible(wide);
    }

    m->tabs->setVisible(!wide);
    m->detail->setVisible(!wide);
    if (changed) {
      m->activePane = nullptr;
      m->controller.setWide(wide);
      m->tree->setLive(wide && m->live());
      m->updateLog();
      m->rebuild(true);
    }

    if (wide) {
      const float l = glacier::util::max(400.f, w * .30f);
      const float r = glacier::util::max(278.f, w * .23f);
      const float cx = x + l + 7;
      const float rx = area.right() - r;
      const float top = y + 38;
      const float h = (area.height - 46) * .73f;
      m->status->setGeometry({x + 398, y, 310, 30});
      m->summary->setGeometry({x + 710, y, w - 710, 30});
      m->heading->setGeometry({x, top, l, 24});
      const float split = top + h * .42f;
      m->overview->setGeometry({x, top + 25, l, split - top - 27});
      m->stateHeading->setGeometry({x, split, l, 25});
      m->tree->setGeometry({x, split + 26, l, top + h - split - 26});
      const float cw = rx - cx - 7;
      m->mapHeading->setGeometry({cx, top, cw, 24});
      m->map->setGeometry({cx, top + 26, cw, h - 26});
      m->side->setGeometry({rx, top, r, 30});
      m->filter->setGeometry({rx, top + 33, r, 28});
      m->properties->setGeometry({rx, top + 65, r, h - 102});
      m->properties->setFirstColumnWidth(80);
      m->copy->setGeometry({rx, top + h - 32, 84, 32});
      m->value->setGeometry({rx + 88, top + h - 32, r - 210, 32});
      m->apply->setGeometry({rx + r - 118, top + h - 32, 118, 32});
      const float bot = top + h + 7;
      m->bottom->setGeometry({x, bot, 300, 30});
      m->clear->setGeometry({x + 308, bot, 80, 30});
      m->follow->setGeometry({x + 400, bot, 125, 30});
      m->count->setGeometry({x + 530, bot, 170, 30});
      m->output->setGeometry({x, bot + 34, w, area.bottom() - bot - 34});
      return;
    }

    m->filter->setGeometry({x + 400, y, glacier::util::max(30.f, w - 400), 30});
    m->summary->setGeometry({x, y + 38, w, 26});
    m->tabs->setGeometry({x, y + 70, w, 32});
    m->grid->setGeometry({x, y + 108, w, glacier::util::max(22.f, area.height - 212)});
    m->properties->setGeometry(m->grid->geometry());
    m->properties->setFirstColumnWidth(118);
    m->detail->setGeometry({x, area.bottom() - 98, w, 26});
    m->status->setGeometry({x, area.bottom() - 28, w, 26});
    y = area.bottom() - 66;
    m->copy->setGeometry({x, y, 116, 32});
    m->clear->setGeometry({x + 122, y, 110, 32});
    m->value->setGeometry({x + 128, y, glacier::util::max(20.f, w - 278), 32});
    m->apply->setGeometry({area.right() - 144, y, 144, 32});
  });
}

GameDebugPanel::~GameDebugPanel() = default;

void GameDebugPanel::setProject(const std::filesystem::path& data) {
  detach();
  m->console.clear();
  m->log.clear();
  m->system = rpgm::databaseInput(rpgm::files::dataFile(data, rpgm::files::SYSTEM));
  m->maps = rpgm::databaseInput(rpgm::files::dataFile(data, rpgm::files::MAP_INFOS));
  m->port->setText(std::to_string(projectPort(data)));
  m->filter->setText("");
  m->offline();
}

void GameDebugPanel::attach(std::uint16_t port) {
  if (port) {
    m->port->setText(std::to_string(port));
  }

  detach();
#if ORE_GAME_DEBUGGER
  int number = asPort(m->port->text());
  if (!number) {
    m->message(glacier::tr("Enter a local port from 1 to 65535."));
    return;
  }

  if (m->inspector.start({.debugPort = static_cast<std::uint16_t>(number), .librarySource = std::string(ws::ORE_INSPECTOR_SCRIPT)})) {
    m->message(glacier::tr("Waiting for the local NW.js play-test…"));
  } else {
    m->message(m->inspector.lastError());
  }

  m->labels();
#endif
}

void GameDebugPanel::detach() {
#if ORE_GAME_DEBUGGER
  m->inspector.stop();
#endif
  m->offline();
}

bool GameDebugPanel::isLive() const {
  return m->live();
}

void GameDebugPanel::poll() {
#if ORE_GAME_DEBUGGER
  const bool wasLive = m->live();
  m->inspector.poll();
  if (wasLive && !m->live() && m->active()) {
    m->offline();
    m->message(glacier::tr("Reloading the play-test…"));
  }

  if (m->live()) {
    const auto now = Clock::now();
    const auto refresh = m->controller.takeRefresh(
        {.state = m->statePending || m->eventsPending || m->pendingMap || m->pendingSelection, .values = std::ranges::contains(m->valuePending, true), .dump = m->pendingDump});
    if (refresh.dump) {
      m->requestDump();
    }

    if (refresh.state || now >= m->nextState) {
      m->refreshState();
    }

    if (refresh.values || now >= m->nextValues) {
      m->refreshValues();
    }
  }
#endif
  if (m->wide) {
    m->tree->poll();
  }

  if (m->dirty) {
    m->rebuild();
  }
}

void GameDebugPanel::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  m->form.setGeometry(rect);
}

bool GameDebugPanel::handleEvent(const glacier::render::InputEvent& e) {
  using enum glacier::render::InputEventType;
  glacier::FocusChain focus(*this);
  if (e.type == MouseDown && e.button == 1) {
    focus.handleEvent(e);
  }

  if (e.type == MouseDown) {
    m->activePane = nullptr;
  }

  if (m->controller.handle(e, e.type == KeyTab ? focus.current() : nullptr, m->output)) {
    return true;
  }

  const glacier::Vec2 point{e.x, e.y};
  if (!m->propertyPage() && m->grid->handleScrollBarEvent(e)) {
    return true;
  }

  if (m->propertyPage() && m->properties->handleScrollBarEvent(e)) {
    return true;
  }

  if (m->wide) {
    for (auto* view : {m->overview, m->output}) {
      if (view->handleScrollBarEvent(e)) {
        return true;
      }
    }

    if (e.type == MouseMove) {
      m->pointer = point;
    }

    if (e.type == MouseDown) {
      m->activePane = m->tree->geometry().contains(point) ? static_cast<glacier::Widget*>(m->tree) : m->map->geometry().contains(point) ? static_cast<glacier::Widget*>(m->map) : nullptr;
    }

    if (e.type == MouseMove) {
      m->tree->handleEvent(e);
      m->map->handleEvent(e);
    } else if (e.type == MouseWheel) {
      if (m->tree->geometry().contains(m->pointer)) {
        return m->tree->handleEvent(e);
      }

      if (m->map->geometry().contains(m->pointer)) {
        return m->map->handleEvent(e);
      }

      for (auto* view : {m->overview, m->output}) {
        if (view->geometry().contains(m->pointer)) {
          return view->handleWheel(e.y, m->pointer);
        }
      }
    } else if (m->activePane) {
      return m->activePane == m->tree ? m->tree->handleEvent(e) : m->map->handleEvent(e);
    }

    if (m->side->handleEvent(e) || m->bottom->handleEvent(e)) {
      return true;
    }

    if (e.type == MouseDown && e.button == 1) {
      for (auto* view : {m->overview, m->output}) {
        if (view->geometry().contains(point)) {
          return view->handleClick(point);
        }
      }
    }
  }

  if (!m->wide && m->tabs->handleEvent(e)) {
    return true;
  }

  if (e.type == MouseMove) {
    m->pointer = point;
    if (m->propertyPage()) {
      m->properties->handleEvent(e);
    } else {
      m->grid->handleMouseMove(point);
    }

    for (auto* item : focus.tabStops()) {
      item->setHovered(item->geometry().contains(point));
    }
  }

  if (e.type == MouseWheel) {
    return m->propertyPage() ? m->properties->handleEvent(e) : m->grid->handleWheel(e.y, m->pointer);
  }

  if (e.type == MouseDown && e.button == 1) {
    auto* item = focus.current();
    if (!item || !item->geometry().contains(point)) {
      return false;
    }

    if (item == m->grid) {
      m->grid->handleClick(point);
    } else if (item == m->properties) {
      if (!m->properties->handleEvent(e)) {
        return false;
      }

      if (e.clicks == 2 && m->apply->isEnabled() && m->properties->rowAt(point) >= 0) {
        if (!m->value->isEnabled()) {
          m->apply->click();
        } else {
          m->properties->setFocused(false);
          m->value->setFocused(true);
        }
      }
    }

    return true;
  }

  auto* current = focus.current();
  if (e.type == FocusLost && current) {
    current->setFocused(false);
    return false;
  }

  if (e.type == KeyEnter && current == m->port) {
    attach();
    return true;
  }

  if (e.type == KeyEnter && current == m->value) {
    m->apply->click();
    return true;
  }

  if (current == m->grid || current == m->properties) {
    if (e.type == KeyCopy) {
      m->copy->click();
      return true;
    }

    if (current == m->properties) {
      if ((e.type == KeyEnter || e.type == KeySpace) && m->apply->isEnabled()) {
        if (!m->value->isEnabled()) {
          m->apply->click();
        } else {
          m->properties->setFocused(false);
          m->value->setFocused(true);
        }

        return true;
      }

      if (e.type != MouseMove && m->properties->handleEvent(e)) {
        return true;
      }
    }
  }

  return focus.handleEvent(e);
}

GameDebug::GameDebug(glacier::dock::WindowManager& windows)
: m_window(windows, glacier::tr("Game Debugger"), 1440, 900)
, m_action(glacier::tr("Game Debugger")) {
  m_action.triggered.connect([this](bool) {
    open();
  });

  m_translation = glacier::translations().changed.connectScoped([this] {
    m_action.setText(glacier::tr("Game Debugger"));
  });
}

bool GameDebug::open(std::uint16_t port) {
  const bool wasOpen = isOpen();
  if (!m_window.open()) {
    return false;
  }

  if (!wasOpen || port) {
    m_panel.attach(port);
  }

  return true;
}

void GameDebug::update(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  m_panel.poll();
  m_window.update(renderer, theme, m_panel);
  if (!isOpen()) {
    m_panel.detach();
  }
}
} // namespace editor
