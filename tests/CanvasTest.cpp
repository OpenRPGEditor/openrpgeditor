#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventGraphic.hpp"
#include "Editor/Map/EventPreviewPages.hpp"
#include "Editor/Map/MapBrowser.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/MapViewport.hpp"
#include "Editor/Map/MapZoom.hpp"
#include "Editor/Map/PreviewClock.hpp"
#include "Editor/Map/PreviewStateController.hpp"
#include "Editor/Map/PreviewStatePanel.hpp"
#include "Editor/Map/SmallEventMarker.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Map/TilePaletteView.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <algorithm>
#include <cstdint>

#include "Database/JsonTransaction.hpp"
#include <cstddef>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
bool checkPage(bool valid, int line, const char* condition) {
  if (!valid) {
    std::println(stderr, "Preview page check failed on line {}. {}", line, condition);
  }

  return valid;
}

#define CHECK_PAGE(condition)                                                                                                                                                                          \
  if (!checkPage((condition), __LINE__, #condition)) {                                                                                                                                                 \
    return false;                                                                                                                                                                                      \
  }

bool previewControls(editor::MapState& state) {
  using enum glacier::render::InputEventType;
  editor::PreviewStatePanel panel(state);
  panel.sync();
  constexpr glacier::Rect bounds{.x = 6, .y = 6, .width = 378, .height = 348};
  panel.setGeometry(bounds);
  const auto* tabs = dynamic_cast<glacier::TabWidget*>(panel.findChild("categories"));
  const auto* tree = dynamic_cast<glacier::TreeView*>(panel.findChild("entries"));
  const auto* filter = dynamic_cast<glacier::LineEdit*>(panel.findChild("filter"));
  const auto* value = dynamic_cast<glacier::LineEdit*>(panel.findChild("variable"));
  const auto* apply = dynamic_cast<glacier::PushButton*>(panel.findChild("apply"));
  CHECK_PAGE(tabs != nullptr && tree != nullptr && filter != nullptr && value != nullptr && apply != nullptr);

  const auto send = [&](glacier::render::InputEventType type, glacier::Rect area, int clicks = 1) {
    const auto point = glacier::util::rectCenter(area);
    panel.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1, .clicks = clicks});
  };

  const auto click = [&](glacier::Rect area, int clicks = 1) {
    send(MouseMove, area);
    send(MouseDown, area, clicks);
    send(MouseUp, area, clicks);
    panel.setGeometry(bounds);
  };

  click(filter->geometry());
  CHECK_PAGE(panel.handleEvent({.type = TextInput, .text = "Show"}));
  CHECK_PAGE(tree->rowCount() == 1 && apply->isEnabled());
  send(MouseDown, apply->geometry());
  CHECK_PAGE(apply->isPressed() && !state.eventActive(2));
  send(MouseMove, filter->geometry());
  send(MouseUp, filter->geometry());
  CHECK_PAGE(!apply->isPressed() && !state.eventActive(2));
  send(MouseDown, apply->geometry());
  panel.handleEvent({.type = FocusLost});
  send(MouseUp, apply->geometry());
  CHECK_PAGE(!apply->isPressed() && !state.eventActive(2));

  click(apply->geometry());
  CHECK_PAGE(state.eventActive(2) && state.graphics.at(1).tileId == 4);
  click(tree->rowRect(0), 2);
  CHECK_PAGE(!state.eventActive(2) && state.graphics.at(1).tileId == 3);
  CHECK_PAGE(panel.handleEvent({.type = KeySpace}) && state.eventActive(2));
  CHECK_PAGE(panel.handleEvent({.type = KeyEnter}) && !state.eventActive(2));

  click(tabs->tabRect(1));
  CHECK_PAGE(tabs->currentIndex() == 1 && tree->rowCount() == 0 && !apply->isEnabled());
  CHECK_PAGE(panel.handleEvent({.type = KeyLeft}) && tabs->currentIndex() == 0);
  CHECK_PAGE(panel.handleEvent({.type = KeyRight}) && tabs->currentIndex() == 1);
  click(filter->geometry());
  CHECK_PAGE(panel.handleEvent({.type = KeySelectAll}));
  CHECK_PAGE(panel.handleEvent({.type = TextInput, .text = "Progress"}));
  panel.setGeometry(bounds);
  CHECK_PAGE(tree->rowCount() == 1 && value->isVisible());
  click(tree->rowRect(0), 2);
  CHECK_PAGE(value->isFocused() && value->selectedText() == "9");
  CHECK_PAGE(panel.handleEvent({.type = TextInput, .text = "12a"}) && !apply->isEnabled());
  panel.handleEvent({.type = KeyEnter});
  CHECK_PAGE(state.previewState()->variables.at(1).value == 9);
  CHECK_PAGE(panel.handleEvent({.type = KeyBackspace}) && apply->isEnabled());
  click(apply->geometry());
  CHECK_PAGE(state.previewState()->variables.at(1).value == 12 && state.graphics.at(1).tileId == 1);
  click(value->geometry());
  CHECK_PAGE(panel.handleEvent({.type = KeySelectAll}));
  CHECK_PAGE(panel.handleEvent({.type = TextInput, .text = "-9"}));
  CHECK_PAGE(panel.handleEvent({.type = KeyEnter}));
  CHECK_PAGE(state.previewState()->variables.at(1).value == -9 && state.graphics.at(1).tileId == 3);
  click(tabs->tabRect(0));
  CHECK_PAGE(tabs->currentIndex() == 0 && !value->isVisible() && !apply->isEnabled());
  CHECK_PAGE(panel.handleEvent({.type = KeyTab}) && filter->isFocused());
  CHECK_PAGE(panel.handleEvent({.type = KeySelectAll}));
  CHECK_PAGE(panel.handleEvent({.type = TextInput, .text = "Show"}));
  panel.setGeometry(bounds);
  send(MouseDown, apply->geometry());
  CHECK_PAGE(apply->isPressed());
  state.setPreviewPages(false);
  state.setPreviewPages(true);
  panel.sync();
  send(MouseUp, apply->geometry());
  CHECK_PAGE(!apply->isPressed() && !state.eventActive(2));
  return true;
}

bool eventPreviewTest() {
  using editor::Json;
  editor::Project project;
  project.data = "event-preview/data";
  project.tileSize = 48;
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
  const auto publish = [&](std::string_view name, const Json& data) {
    project.documents->publish(project.data / name, std::make_shared<rpgm::JsonTransaction>(data, data.dump()));
  };
  publish(rpgm::files::SYSTEM, {{"switches", {"", "", "", "Show"}}, {"variables", {"", "Progress"}}, {"partyMembers", {1, 2, 4, 5, 6, 7}}, {"startMapId", 425}, {"startX", 4}, {"startY", 3}});
  publish(rpgm::files::ACTORS, Json::array({nullptr, {{"id", 1}}, nullptr, {{"id", 3}}, {{"id", 4}}, {{"id", 5}}, {{"id", 6}}, {{"id", 7}}}));
  publish(rpgm::files::TILESETS, Json::array({nullptr, {{"name", "Floor"}, {"tilesetNames", std::vector<std::string>(9)}, {"flags", {0, 0, 0, 0, 0, 15}}}}));

  editor::EventPreviewPages rules(project.documents.get());
  const auto allowed = [&](Json conditions) {
    return rules.select(109, Json{{"pages", Json::array({{{"conditions", std::move(conditions)}}})}}) == 0;
  };

  for (const auto* key : {"switch1Valid", "switch2Valid", "selfSwitchValid", "itemValid"}) {
    CHECK_PAGE(!allowed({{key, true}}));
    CHECK_PAGE(allowed({{key, false}}));
  }

  using Kind = editor::EventPreviewPages::Kind;
  CHECK_PAGE(!rules.setValue(Kind::Switch, 0, 1));
  CHECK_PAGE(!rules.setValue(Kind::Switch, 3, 2));
  CHECK_PAGE(!rules.setValue(Kind::Variable, 2, 8));
  CHECK_PAGE(rules.setValue(Kind::Variable, 1, -2));
  CHECK_PAGE(allowed({{"variableValid", true}, {"variableId", 1}, {"variableValue", -2}}));
  CHECK_PAGE(!allowed({{"variableValid", true}, {"variableId", 1}, {"variableValue", -1}}));
  CHECK_PAGE(allowed({{"variableValid", true}, {"variableValue", 0}}));
  CHECK_PAGE(allowed({{"variableValid", true}, {"variableValue", -9}}));
  CHECK_PAGE(!allowed({{"variableValid", true}, {"variableValue", 1}}));
  CHECK_PAGE(!allowed({{"actorValid", true}, {"actorId", 2}}));
  CHECK_PAGE(!allowed({{"actorValid", true}, {"actorId", 3}}));
  CHECK_PAGE(allowed({{"actorValid", true}, {"actorId", 7}}));
  CHECK_PAGE(!allowed({{"actorValid", true}, {"actorId", 1}, {"switch2Valid", true}}));
  CHECK_PAGE(rules.select(109, Json{{"pages", Json::array({Json::object(), nullptr, false})}}) == 0);
  CHECK_PAGE(rules.select(109, Json{{"pages", Json::array()}}) == -1);

  Json events = Json::array({nullptr, nullptr, nullptr, nullptr, nullptr, nullptr});
  auto first = editor::defaultEventPage();
  first.at("image").at("tileId") = 1;
  auto patrol = first;
  patrol.at("conditions") = {{"actorValid", true}, {"actorId", 1}, {"variableValid", true}, {"variableValue", 0}};
  patrol.at("image").at("tileId") = 3;
  patrol.at("priorityType") = 2;
  patrol.at("stepAnime") = true;
  patrol.at("moveType") = 3;
  patrol.at("moveSpeed") = 6;
  patrol.at("moveFrequency") = 5;
  patrol.at("moveRoute").at("list") = Json::array({{{"code", 3}}, {{"code", 0}}});
  auto hidden = patrol;
  hidden.at("conditions") = {{"switch1Valid", true}, {"switch1Id", 3}};
  hidden.at("image").at("tileId") = 4;
  hidden.at("priorityType") = 1;
  auto blockingTile = hidden;
  blockingTile.at("image").at("tileId") = 5;
  blockingTile.at("priorityType") = 0;

  events.at(1) = editor::defaultEvent(1, 0, 1);
  auto advanced = first;
  advanced.at("conditions") = {{"variableValid", true}, {"variableId", 1}, {"variableValue", 12}};
  events.at(1).at("pages") = Json::array({first, patrol, hidden, advanced});
  events.at(2) = editor::defaultEvent(2, 1, 1);
  events.at(2).at("pages") = Json::array({hidden});
  events.at(4) = editor::defaultEvent(4, 2, 1);
  events.at(4).at("pages") = Json::array({blockingTile});
  events.at(5) = editor::defaultEvent(5, 3, 1);
  events.at(5).at("pages") = Json::array();
  const Json map = {{"width", 6}, {"height", 4}, {"tilesetId", 1}, {"data", std::vector<int>(std::size_t{6} * 4 * 6)}, {"events", events}};
  editor::MapState startup;
  startup.setPreviewPages(true);
  CHECK_PAGE(!startup.load(project, {425, "Preview"}, false, &map).hasErrors());
  CHECK_PAGE(startup.eventActive(0) && startup.graphics.at(1).tileId == 3 && !startup.eventActive(2));

  editor::MapState state;
  CHECK_PAGE(!state.load(project, {425, "Preview"}, false, &map).hasErrors());
  CHECK_PAGE(state.actors.size() == 5 && state.actors.front().id == 0 && state.eventActive(0));
  CHECK_PAGE(state.graphics.at(1).tileId == 1 && state.graphics.at(2).tileId == 4);
  CHECK_PAGE(!state.canStep(1, 0, 1, 1, 0) && !state.passage(2, 1, 4));

  state.setPreviewPages(true);
  CHECK_PAGE(state.actors.size() == 5 && state.eventActive(0) && state.eventActive(1));
  CHECK_PAGE(!state.eventActive(2) && !state.eventActive(3) && !state.eventActive(4));
  CHECK_PAGE(state.eventRow(4) == 3 && state.actors.at(1).priority == 2 && state.graphics.at(1).tileId == 3);
  CHECK_PAGE(state.motion.at(1).type == 3 && state.motion.at(1).stepping && state.motion.at(1).speed == 6);
  CHECK_PAGE(state.graphics.at(2).tileId == 0 && state.motion.at(2).through && state.motion.at(2).route.empty());
  CHECK_PAGE(state.canStep(1, 0, 1, 1, 0) && state.passage(2, 1, 4) && !state.canStep(2, 1, 1, 1, 0));
  state.tickPreview();
  CHECK_PAGE(state.motion.at(1).x == 1 && state.motion.at(1).realX == .25F && state.actors.at(1).x == 0);
  CHECK_PAGE(state.graphics.at(1).direction == 6 && state.motion.at(2).x == 1 && !state.motion.at(2).moving());
  CHECK_PAGE(state.updated() == map && !state.isModified());

  CHECK_PAGE(state.previewState()->switches.at(3).name == "Show");
  editor::PreviewStateController controller(state);
  CHECK_PAGE(controller.sync() && !controller.sync());
  controller.filter(Kind::Variable, "Progress");
  CHECK_PAGE(controller.idAt(0) == 1 && controller.idAt(1) == 0);
  CHECK_PAGE(!controller.apply(0, "") && !controller.apply(0, "4.1") && !controller.apply(0, "3x") && !controller.apply(0, "9223372036854775808"));
  CHECK_PAGE(controller.apply(0, "-9") && state.previewState()->variables.at(1).value == -9);
  CHECK_PAGE(controller.apply(0, "9") && state.previewState()->variables.at(1).value == 9);
  CHECK_PAGE(state.motion.at(1).realX == .25F);
  controller.filter(Kind::Switch, "0003");
  CHECK_PAGE(controller.idAt(0) == 3 && controller.apply(0, {}));
  CHECK_PAGE(state.eventActive(2) && state.graphics.at(1).tileId == 4 && state.motion.at(1).realX == .25F);
  CHECK_PAGE(controller.apply(0, {}));
  CHECK_PAGE(!state.eventActive(2) && state.graphics.at(1).tileId == 3);
  CHECK_PAGE(state.updated() == map && !state.isModified());
  CHECK_PAGE(previewControls(state));
  CHECK_PAGE(state.updated() == map && !state.isModified());
  state.setPreviewPages(false);
  CHECK_PAGE(!state.previewState() && !state.setPreviewValue(Kind::Switch, 3, 1));
  CHECK_PAGE(!controller.apply(0, {}) && controller.sync() && controller.idAt(0) == 0);
  CHECK_PAGE(state.graphics.at(1).tileId == 1 && state.graphics.at(2).tileId == 4 && state.actors.at(1).priority == 1);
  CHECK_PAGE(state.eventActive(4) && state.eventAt(1, 1) == 2 && !state.motion.at(2).through && state.motion.at(1).x == 0);
  return true;
}

bool tileMarkerTest() {
  namespace render = glacier::render;
  render::Renderer renderer({.backend = render::BackendType::Null, .initialWidth = 320, .initialHeight = 240});
  editor::MapTiles tiles;
  tiles.images.at(5) = glacier::Image::fromRGBA8(96, 48, std::vector<std::uint8_t>(96UZ * 48 * 4, 255));
  editor::EventGraphic graphic;
  editor::SmallEventMarker marker;
  for (const float opacity : {.5F, 1.F}) {
    renderer.beginFrame(glacier::Theme::dark());
    graphic.tileId = 1;
    graphic.paintJailed(renderer, tiles, {.x = 0, .y = 0, .width = 48, .height = 48}, false, opacity);
    graphic.tileId = 0;
    graphic.sheet = tiles.images.at(5);
    graphic.source = {.x = 0, .y = 0, .width = .5F, .height = 1};
    graphic.paintJailed(renderer, tiles, {.x = 48, .y = 0, .width = 48, .height = 48}, false, opacity);
    marker.paint(renderer, {.x = 96, .y = 0, .width = 12, .height = 12}, 48, opacity);
    renderer.endFrame(false);
    const auto& vertices = renderer.drawList().vertices;
    CHECK_PAGE(!vertices.empty());
    const auto alpha = vertices.back().colorABGR >> 24U;
    CHECK_PAGE(opacity == 1.F ? alpha == 255 : (alpha == 127 || alpha == 128));
    CHECK_PAGE(std::ranges::all_of(vertices, [alpha](const auto& vertex) {
      return (vertex.colorABGR >> 24U) <= alpha;
    }));
  }

  return true;
}

#undef CHECK_PAGE

struct MapBrowserFixture {
  editor::Project project;
  editor::MapTreeDocument document;
  editor::MapBrowser browser{project};

  bool open() {
    std::error_code ec;
    const auto root = std::filesystem::temp_directory_path(ec) / std::format("ore-map-browser-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    if (ec || !std::filesystem::create_directory(root, ec)) {
      return false;
    }

    project.data = root / "data";
    if (!std::filesystem::create_directory(root / "oreconfig", ec)) {
      return false;
    }

    project.extensionsEnabled = true;
    project.title = "Fernwater";
    project.editMapId = 1;
    project.maps = {{1, "Village", 0, 1}, {3, "Tavern", 1, 2}, {4, "Cellar", 3, 3}, {7, "Forest", 0, 4}};
    project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
    auto publish = [&](const char* name, const editor::Json& data) {
      project.documents->publish(project.data / name, std::make_shared<rpgm::JsonTransaction>(data, data.dump()));
    };

    auto index = editor::Json::array();
    for (const auto& map : project.maps) {
      index[map.id] = {{"id", map.id}, {"parentId", map.parentId}, {"order", map.order}, {"name", map.name}, {"expanded", true}};
    }

    publish("MapInfos.json", index);
    publish("System.json", {{"editMapId", 1}});
    if (!browser.ready() || !document.open(project)) {
      return false;
    }

    browser.setDocument(document);
    browser.widget().setGeometry({0, 0, 355, 460});
    browser.mapRequested.connect([this](int index) {
      browser.select(index);
    });

    browser.open(0);
    return true;
  }

  ~MapBrowserFixture() {
    std::error_code ec;
    if (!project.data.empty()) {
      std::filesystem::remove_all(project.data.parent_path(), ec);
    }
  }
};

int mapBrowserTest() {
  using enum glacier::render::InputEventType;
  using Action = editor::MapBrowser::Action;
  using Drop = glacier::TreeView::DropPosition;
  MapBrowserFixture fixture;
  if (!fixture.open()) {
    return 60;
  }

  auto& [project, document, browser] = fixture;
  auto& tree = browser.tree();
  int changed = 0;
  int requested = -1;
  Action action{};
  browser.changed.connect([&] {
    ++changed;
  });

  browser.actionRequested.connect([&](Action command, int id) {
    action = command;
    requested = id;
  });

  auto pointer = [&](glacier::render::InputEventType type, int row, float offset = 10, int button = 1) {
    auto rect = tree.rowRect(row);
    return browser.handle({.type = type, .x = rect.x + 102, .y = rect.y + offset, .button = button});
  };

  auto drag = [&](int source, int target, float offset, std::optional<Drop> expected) {
    pointer(MouseDown, source);
    pointer(MouseMove, target, offset);
    auto drop = tree.dropTarget();
    bool correct = expected ? drop && drop->position == *expected : !drop;
    pointer(MouseUp, target, offset);
    return correct && !tree.isDragging();
  };

  if (!drag(1, 3, 10, {}) || changed || !drag(4, 2, 2, Drop::Before) || changed != 1 || tree.rowLabel(2) != "Forest") {
    return 61;
  }

  if (!drag(2, 3, 18, Drop::After) || tree.rowLabel(4) != "Forest" || !drag(4, 0, 10, Drop::Into) || document.info(7)->at("parentId") != 0) {
    return 62;
  }

  pointer(MouseDown, 4);
  pointer(MouseMove, 2);
  if (!tree.isDragging() || !browser.handle({.type = KeyEscape}) || tree.isDragging() || changed != 3) {
    return 63;
  }

  if (!pointer(MouseDown, 2, 10, 3) || !browser.menuOpen() || project.editMapId != 3) {
    return 64;
  }

  browser.handle({.type = KeyDown});
  browser.handle({.type = KeyEnter});
  if (browser.menuOpen() || action != Action::Properties || requested != 3) {
    return 65;
  }

  if (!browser.handle({.type = KeyCut}) || action != Action::Cut || requested != 3) {
    return 83;
  }

  browser.handle({.type = KeyCopy});
  if (action != Action::Copy || requested != 3) {
    return 66;
  }

  browser.handle({.type = KeyPaste});
  if (action != Action::Copy) {
    return 67;
  }

  browser.canPaste = [] {
    return true;
  };

  browser.handle({.type = KeyPaste});
  if (action != Action::Paste) {
    return 68;
  }

  pointer(MouseDown, 0, 10, 3);
  browser.handle({.type = KeyDown});
  browser.handle({.type = KeyEnter});
  if (action != Action::New || requested != 0 || project.editMapId != 3) {
    return 69;
  }

  pointer(MouseDown, 1, 10, 3);
  browser.handle({.type = KeyUp});
  browser.handle({.type = KeyEnter});
  if (document.state(1) != MapStateType::LowPriority || !tree.roots()[0].children[0].labelColor) {
    return 70;
  }

  project.extensionsEnabled = false;
  browser.refresh();
  if (tree.roots()[0].children[0].labelColor) {
    return 71;
  }

  pointer(MouseDown, 1, 10, 3);
  browser.handle({.type = KeyUp});
  browser.handle({.type = KeyEnter});
  if (action != Action::Shift || requested != 1) {
    return 72;
  }

  browser.canGenerateDungeon = [] {
    return true;
  };

  pointer(MouseDown, 3, 10, 3);
  browser.handle({.type = KeyUp});
  browser.handle({.type = KeyEnter});
  if (action != Action::Dungeon || requested != 4) {
    return 73;
  }

  browser.handle({.type = KeyFind});
  browser.handle({.type = TextInput, .text = "Cellar"});
  pointer(MouseDown, 3);
  pointer(MouseMove, 0);
  if (!tree.isDragging() || !browser.handle({.type = KeyEscape}) || tree.isDragging() || !browser.filtering()) {
    return 76;
  }

  if (!browser.filtering() || tree.rowCount() != 4 || !drag(3, 0, 10, Drop::Into) || !browser.filtering() || tree.rowCount() != 2) {
    return 74;
  }

  pointer(MouseDown, 1, 10, 3);
  browser.handle({.type = KeyEscape});
  if (browser.menuOpen() || !browser.filtering()) {
    return 75;
  }

  browser.handle({.type = KeyEscape});
  const auto row = tree.rowForMap(project.indexOfMap(4));
  pointer(MouseDown, row, 10, 3);
  const auto anchor = tree.rowRect(row);
  for (auto type : {MouseDown, MouseUp}) {
    browser.handle({.type = type, .x = anchor.x + 128, .y = anchor.y + 24, .button = 1});
  }

  if (browser.menuOpen() || action != Action::Properties || requested != 4) {
    return 77;
  }

  auto menuAction = [&](int steps, Action expected) {
    browser.handle({.type = KeyMenu});
    if (!browser.menuOpen()) {
      return false;
    }

    for (int i = 0; i < steps; ++i) {
      browser.handle({.type = KeyDown});
    }

    browser.handle({.type = KeyEnter});
    return !browser.menuOpen() && action == expected && requested == 4;
  };

  if (!menuAction(3, Action::Sample) || !menuAction(4, Action::SavePreset) || !menuAction(5, Action::Cut) || !menuAction(6, Action::Copy) || !menuAction(10, Action::Merge)) {
    return 78;
  }

  pointer(MouseDown, row, 10, 3);
  browser.handle({.type = FocusLost});
  if (browser.menuOpen()) {
    return 79;
  }

  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
  auto theme = glacier::Theme::dark();
  glacier::MenuBar metrics;
  auto* menu = metrics.addMenu({});
  menu->addAction(menu->emplaceChild<glacier::Action>("Edit", menu));
  const auto first = metrics.actionRect(0, 0);
  const float padding = 2 * (first.y - metrics.dropdownRect(0).y);
  const float shortHeight = padding + (5 * first.height);
  auto shortMenu = [&] {
    browser.renderOverlay(renderer, theme, {.x = 0, .y = 0, .width = 355, .height = shortHeight});
  };

  pointer(MouseDown, row, 10, 3);
  shortMenu();
  browser.handle({.type = KeyUp});
  browser.handle({.type = KeyEnter});
  if (!browser.menuOpen()) {
    return 80;
  }

  shortMenu();
  browser.handle({.type = KeyDown});
  browser.handle({.type = KeyDown});
  browser.handle({.type = KeyEnter});
  if (browser.menuOpen() || action != Action::SavePreset) {
    return 81;
  }

  pointer(MouseDown, row, 10, 3);
  shortMenu();
  browser.handle({.type = MouseWheel, .y = -1});
  browser.renderOverlay(renderer, theme, {.x = 0, .y = 0, .width = 355, .height = shortHeight + 1});
  for (int step = 0; step < 3; ++step) {
    browser.handle({.type = KeyDown});
  }

  browser.handle({.type = KeyEnter});
  if (browser.menuOpen() || action != Action::Cut || requested != 4) {
    return 84;
  }

  pointer(MouseDown, row, 10, 3);
  shortMenu();
  for (int step = 0; step < 4; ++step) {
    browser.handle({.type = MouseWheel, .y = -1});
  }

  shortMenu();
  browser.handle({.type = KeyUp});
  browser.handle({.type = KeyEnter});
  if (browser.menuOpen() || action != Action::Dungeon) {
    return 82;
  }

  pointer(MouseDown, row, 10, 3);
  shortMenu();
  browser.handle({.type = MouseWheel, .y = -1});
  browser.renderOverlay(renderer, theme, {.x = 0, .y = 0, .width = 355, .height = 20 * first.height});
  browser.handle({.type = KeyDown});
  browser.handle({.type = KeyEnter});
  if (browser.menuOpen() || action != Action::Properties || requested != 4) {
    return 85;
  }

  pointer(MouseDown, row, 10, 3);
  browser.clearDocument();
  browser.handle({.type = KeyCut});
  if (browser.menuOpen() || action != Action::Properties) {
    return 86;
  }

  browser.setDocument(document);
  if (!browser.handle({.type = KeyCut}) || action != Action::Cut || requested != 4) {
    return 87;
  }

  return 0;
}
} // namespace

namespace {
bool zoomTest() {
  using enum glacier::render::InputEventType;
  using glacier::Key;
  constexpr glacier::Rect frame{.x = 10, .y = 20, .width = 1014, .height = 814};
  constexpr glacier::Vec2 pointer{.x = 235, .y = 142};
  editor::MapZoom zoom;
  editor::MapViewport viewport;
  viewport.layout(frame, 51 * 48, 50 * 48);
  viewport.scrollTo(144, 144);
  const auto start = viewport.origin();
  if (zoom.wheelTarget(.25F) != 4 || zoom.wheelTarget(.5F) != 4 || zoom.wheelTarget(.25F) != 5) {
    return false;
  }

  zoom.setStep(5);
  viewport.rescale(frame, 51 * 60, 50 * 60, zoom.scale(), pointer);
  if (zoom.percent() != 125 || viewport.origin() != editor::MapZoom::anchored(start, pointer, 1.25F)) {
    return false;
  }

  viewport.rescale(frame, 51 * 48, 50 * 48, 1.F / zoom.scale(), pointer);
  return viewport.origin() == start && zoom.shortcut({.type = KeyInput, .control = true, .key = Key::Minus}) == 4 &&
         zoom.shortcut({.type = KeyInput, .shift = true, .control = true, .key = Key::Equal}) == 6 && zoom.shortcut({.type = KeyInput, .control = true, .key = Key::Digit0}) == 4 &&
         !zoom.shortcut({.type = KeyInput, .key = Key::Equal});
}

bool panTest() {
  using Input = glacier::render::InputEventType;
  editor::MapViewport viewport;
  viewport.layout({.x = 10, .y = 20, .width = 214, .height = 164}, 800, 600);
  viewport.scrollTo(100, 120);
  constexpr int middle = 2;
  const auto grab = [&] {
    return viewport.pan({.type = Input::MouseDown, .x = 70, .y = 60, .button = middle});
  };
  if (viewport.pan({.type = Input::MouseDown, .x = 215, .y = 50, .button = middle}) || !grab() || !viewport.dragging()) {
    return false;
  }

  if (!viewport.pan({.type = Input::MouseMove, .x = 100, .y = 40, .leftButtonHeld = false}) || viewport.offset().x != 70 || viewport.offset().y != 140) {
    return false;
  }

  viewport.pan({.type = Input::MouseMove, .x = 250, .y = 55});
  if (viewport.offset().x != 0 || !viewport.pan({.type = Input::MouseUp, .x = 90, .y = 70, .button = middle}) || viewport.dragging() || viewport.offset().x != 80 || viewport.offset().y != 110) {
    return false;
  }

  for (const auto reason : {Input::FocusLost, Input::MouseLeave, Input::KeyEscape}) {
    if (!grab()) {
      return false;
    }

    viewport.pan({.type = reason});
    if (viewport.dragging() || viewport.pan({.type = Input::MouseMove, .x = 120, .y = 50})) {
      return false;
    }
  }

  return viewport.offset().x == 80 && viewport.offset().y == 110;
}
} // namespace

int main() {
  if (!tileMarkerTest() || !panTest() || !zoomTest()) {
    return 92;
  }

  if (!eventPreviewTest()) {
    return 1;
  }

  if (int code = mapBrowserTest()) {
    return code;
  }

  using editor::PreviewClock;
  for (int hz : {24, 30, 60, 144, 240, 3400}) {
    PreviewClock clock;
    const auto start = PreviewClock::Clock::time_point{};
    clock.reset(start);
    editor::EventGraphic event;
    event.stepping = true;
    event.animationWait = 15;
    int steps = 0;
    for (int i = 0; i <= hz * 10; ++i) {
      clock.advance(start + std::chrono::nanoseconds(1000000000LL * i / hz), [&] {
        ++steps;
        event.tick();
      });

      if (event.pattern != (1 + steps / 15) % 4) {
        return 20;
      }
    }

    if (clock.frame() != 600 || steps != 600) {
      return 21;
    }
  }

  for (int dir = 0; dir < 256; ++dir) {
    if (TileHelper::wallShapeToDir(TileHelper::wallDirToShape(dir)) != (dir & 0xf0)) {
      return 23;
    }
  }

  if (TileHelper::floorShapeToDir(-1) || TileHelper::floorShapeToDir(48) || TileHelper::floorDirToShape(256)) {
    return 24;
  }

  editor::MapTiles tiles;
  editor::TilePaletteView palette(tiles);
  for (int page = 1; page <= 5; ++page) {
    palette.selectPage(page);
    const int base = page == 5 ? 0 : (page - 1) * 256;
    if (palette.tileAt(0) != base || palette.tileAt(255) != base + 255 || palette.tileAt(256) != -1) {
      return 22;
    }
  }

  // The region palette has a blank eraser, followed by twelve repeating hues.
  if (editor::regionColor(0).a >= editor::regionColor(1).a || editor::regionColor(1).r <= editor::regionColor(1).g) {
    return 25;
  }

  for (int i = 1; i < 256; ++i) {
    if (editor::regionColor(i) != editor::regionColor(i + 12)) {
      return 26;
    }

    for (int j = 1; j < 12; ++j) {
      if (editor::regionColor(i) == editor::regionColor(i + j)) {
        return 27;
      }
    }
  }

  int layer = -1;
  int region = -1;
  palette.picked.connect([&](int selectedLayer, int id) {
    layer = selectedLayer;
    region = id;
  });

  // With no optional sheets only A and R remain, centered in the panel.
  palette.setGeometry({10, 20, 270, 290});
  palette.selectPage(0);
  const auto click = [&](float x, float y) {
    palette.handle({.type = glacier::render::InputEventType::MouseDown, .x = x, .y = y, .button = 1}, {x, y});
  };

  click(169, 295);
  if (layer != 5 || region != 0) {
    return 28;
  }

  editor::MapDocument painted;
  painted.reset(8, 32, editor::MapDocument::Layer(256));
  for (int i = 0; i < 256; ++i) {
    if (i && i % 64 == 0) {
      palette.handle({.type = glacier::render::InputEventType::MouseWheel, .y = -256.f / 48}, {100, 150});
    }

    click(10 + i % 8 * 32 + 16, 20 + i % 64 / 8 * 32 + 16);
    if (layer != 5 || region != i) {
      return 29;
    }

    painted.begin(i, editor::MapDocument::Tool::Pencil, region);
    painted.commit();
    if (painted.cells()[i] != i) {
      return 30;
    }
  }

  palette.sample(0);
  click(20, 30);
  if (region != 0) {
    return 31;
  }

  painted.begin(255, editor::MapDocument::Tool::Pencil, region);
  painted.commit();
  if (painted.cells().back()) {
    return 32;
  }

  painted.undo();
  if (painted.cells().back() != 255) {
    return 33;
  }

  tiles.flags.resize(8192);
  tiles.flags[2816] = 0x80;
  tiles.flags[20] = 0x90;
  if (!tiles.isTable(2816) || tiles.isTable(20) || !tiles.isUpper(20) || tiles.isUpper(2816) || tiles.isUpper(-1) || tiles.isUpper(8192)) {
    return 9;
  }

  editor::Project project;
  project.title = "Fortress";
  project.maps = {{7, "Tower", 5, 2}, {5, "Castle", 0, 1}, {9, "Tower", 0, 3}};
  editor::MapTree tree;
  tree.populate(project);
  if (tree.rowLabel(0) != "Fortress" || tree.mapIndex(0) != -1 || tree.mapIndex(1) != 1 || tree.mapIndex(2) != 0) {
    return 1;
  }

  const auto& root = tree.roots().front();
  if (root.icon.isNull() || root.children[0].icon.isNull() || root.icon == root.children[0].icon || root.children[0].icon != root.children[0].children[0].icon) {
    return 34;
  }

  tree.setGeometry({0, 0, 300, 110});
  if (!tree.handleClick({48, tree.rowRect(1).y + 10}) || tree.mapIndex(tree.selectedRow()) != 1 || !root.children[0].expanded) {
    return 35;
  }

  if (!tree.handleClick({29, tree.rowRect(1).y + 10}) || root.children[0].expanded) {
    return 36;
  }

  if (tree.mapIndex(2) != 2 || tree.rowForMap(0) != -1) {
    return 2;
  }

  tree.roots()[0].expanded = false;
  if (tree.mapIndex(1) != -1) {
    return 3;
  }

  // Sparse IDs, saved folding, and the active map must agree with the
  // project order even when the first array entry is deep in the hierarchy.
  project.maps = {{1, "Hidden", 425, 211}, {425, "Villa", 355, 210}, {19, "Game Start", 0, 1}, {355, "Island", 0, 209}, {117, "Select", 19, 2}};
  for (auto& map : project.maps) {
    map.expanded = false;
  }

  project.editMapId = 42;
  if (project.initialMapIndex() != 2) {
    return 37;
  }

  project.editMapId = 425;
  const int index = project.initialMapIndex();
  project.revealMap(index);
  tree.populate(project);
  tree.setSelectedRow(tree.rowForMap(index));
  if (index != 1 || tree.selectedRow() != 3 || tree.rowLabel(1) != "Game Start" || tree.rowLabel(2) != "Island" || tree.rowLabel(3) != "Villa" || tree.rowCount() != 4 || tree.rowForMap(0) != -1 ||
      tree.rowForMap(4) != -1 || tree.mapIndex(3) != 1) {
    return 38;
  }

  editor::MapBrowser maps(project);
  if (!maps.ready()) {
    return 39;
  }

  maps.widget().setGeometry({0, 0, 355, 380});
  int opened = -1;
  maps.mapRequested.connect([&](int next) {
    opened = next;
    maps.select(next);
  });

  maps.open(index);
  using enum glacier::render::InputEventType;
  if (!maps.handle({.type = KeyFind}) || !maps.handle({.type = TextInput, .text = "sELEct"}) || maps.tree().rowCount() != 3 || maps.tree().rowLabel(1) != "Game Start" ||
      maps.tree().rowLabel(2) != "Select" || opened != -1 || project.maps[2].expanded) {
    return 40;
  }

  if (!maps.handle({.type = KeyFindNext}) || opened != 4) {
    return 41;
  }

  if (!maps.handle({.type = KeyEscape}) || maps.filtering() || maps.tree().mapIndex(maps.tree().selectedRow()) != 4 || !project.maps[2].expanded || project.maps[1].expanded) {
    return 42;
  }

  maps.find();
  maps.handle({.type = TextInput, .text = "xyz123"});
  if (maps.tree().mapIndex(1) != -1 || !maps.handle({.type = KeyEnter}) || opened != 4) {
    return 43;
  }

  const auto* search = dynamic_cast<glacier::LineEdit*>(maps.widget().widget("searchMaps"));

  if (search == nullptr || !maps.handle({.type = KeyDelete}) || search->text() != "xyz123") {
    return 93;
  }

  maps.handle({.type = KeyHome});
  maps.handle({.type = KeyDelete, .shift = true});
  maps.handle({.type = KeyRight, .shift = true});
  maps.handle({.type = KeyRight, .shift = true});

  if (search->selectedText() != "yz" || !maps.handle({.type = KeyDelete}) || search->text() != "123") {
    return 94;
  }

  maps.handle({.type = KeySelectAll});
  maps.handle({.type = TextInput, .text = "425"});
  if (!maps.handle({.type = KeyEnter}) || opened != 1) {
    return 44;
  }

  maps.handle({.type = KeySelectAll});
  maps.handle({.type = KeyDelete});
  maps.handle({.type = TextInput, .text = "i"});
  if (!maps.handle({.type = KeyFindNext, .shift = true}) || opened != 3) {
    return 45;
  }

  editor::MapViewport viewport;
  viewport.layout({10, 20, 1014, 814}, 51 * 48, 50 * 48);
  glacier::render::InputEvent event{};
  using enum glacier::render::InputEventType;
  event.type = MouseWheel;
  event.y = -1;
  if (viewport.handle(event, {0, 0}) || !viewport.handle(event, {30, 30}) || viewport.origin().y != -28) {
    return 4;
  }

  event.shift = true;
  for (int i = 0; i < 10000; ++i) {
    viewport.handle(event, {30, 30});
  }

  if (viewport.origin().x != 10 - (51 * 48 - 1000)) {
    return 5;
  }

  event.type = MouseDown;
  event.button = 1;
  event.x = 1018;
  event.y = 60;
  if (!viewport.handle(event, {})) {
    return 6;
  }

  event.type = MouseMove;
  event.y = 2000;
  viewport.handle(event, {});
  event.type = MouseUp;
  viewport.handle(event, {});
  if (viewport.origin().y != 20 - (50 * 48 - 800)) {
    return 7;
  }

  viewport.layout({10, 20, 1014, 814}, 100, 100);
  return viewport.origin().x == 10 && viewport.origin().y == 20 ? 0 : 8;
}
