#include "Editor/Map/MapSampleDialog.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Map/MapOperations.hpp"

#include "glacier/core/LayoutDirection.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <fstream>

int main(int argc, char** argv) {
  using enum glacier::render::InputEventType;
  namespace fs = std::filesystem;
  if (argc != 2) {
    return 1;
  }

  const fs::path base = argv[1];
  const auto samples = base / "samplemaps";
  std::error_code ec;
  fs::create_directories(samples, ec);
  if (ec) {
    return 2;
  }

  auto first = editor::MapOperations::create(8, 6);
  first["displayName"] = "Forest";
  const auto last = editor::MapOperations::create(13, 10);
  std::ofstream(samples / "Map003.json") << last;
  std::ofstream(samples / "Map002.json") << "{bad";
  std::ofstream(samples / "Map001.json") << first;
  std::ofstream(samples / "Map0000.json") << last;
  const auto project = base / "project" / "data";
  fs::create_directories(project, ec);
  if (ec) {
    return 3;
  }

  std::ofstream(project / "Map001.json") << last;
  std::ofstream(project / "MapInfos.json") << "[]";
  const glacier::Rect area{0, 0, 800, 600};
  editor::MapSampleDialog dialog;
  int accepted = 0;
  dialog.accepted.connect([&] {
    ++accepted;
  });

  dialog.open(base);
  dialog.layout(area);
  if (!dialog.isOpen() || dialog.name() != "Forest" || dialog.map() != first) {
    return 4;
  }

  dialog.handle({.type = KeyDown}, area);
  dialog.handle({.type = KeyEnter}, area);
  if (!dialog.isOpen() || !dialog.map().is_null() || accepted != 0) {
    return 5;
  }

  dialog.handle({.type = KeyEnd}, area);
  dialog.handle({.type = KeyEnter}, area);
  if (dialog.isOpen() || dialog.name() != "Map003" || dialog.map() != last || accepted != 1) {
    return 6;
  }

  dialog.open(project);
  dialog.layout(area);
  if (!dialog.map().is_null()) {
    return 7;
  }

  dialog.handle({.type = KeyEscape}, area);
  if (dialog.isOpen() || accepted != 1) {
    return 8;
  }

  dialog.open(samples);
  dialog.layout(area);
  const auto controls = glacier::FocusChain(dialog).tabStops();
  if (controls.empty()) {
    return 9;
  }

  const auto* list = dynamic_cast<glacier::ListWidget*>(controls.front());
  if (!list || list->count() != 3 || dialog.map() != first) {
    return 10;
  }

  const auto bounds = list->geometry();
  glacier::render::InputEvent click{.type = MouseDown};
  click.x = bounds.x + 15;
  click.y = bounds.y + 2.5f * list->rowHeight();
  click.button = 1;
  click.clicks = 2;
  dialog.handle(click, area);
  if (dialog.isOpen() || accepted != 2 || dialog.map() != last) {
    return 11;
  }

  // An optional index supplies the labels, never a map path or executable code.
  const auto loose = base / "loose";
  fs::create_directories(loose / "resources/maps", ec);
  fs::create_directories(loose / "resources/qml/Map", ec);
  if (ec) {
    return 12;
  }

  std::ofstream(loose / "resources/maps/Map001.json") << first;
  std::ofstream(loose / "resources/maps/Map003.json") << last;
  const auto index = loose / "resources/qml/Map/Dialog_MapLoader.qml";
  std::ofstream(index) << R"(property var mapNames: [qsTr("North", "Zone"), qsTr("East"), qsTr("South"),])";
  dialog.open(loose);
  dialog.layout(area);
  if (list->count() != 2 || list->currentText() != "North" || dialog.name() != "Forest") {
    return 13;
  }

  dialog.handle({.type = KeyEnd}, area);
  if (dialog.name() != "South" || dialog.map() != last) {
    return 14;
  }

  const auto explicitIndex = base / "names.qml";
  std::ofstream(explicitIndex) << R"(property var sampleMapData: [[0, qsTr("Village","Zone")], [0, qsTr("Tower")], [1, qsTr("Tower \"B\"","Zone")]])";
  if (!dialog.loadSampleNames(explicitIndex) || dialog.name() != "Tower \"B\"" || list->currentRow() != 1 || !list->currentText().starts_with("    ")) {
    return 15;
  }

  std::ofstream(explicitIndex) << R"(property var mapNames: [qsTr("one")])";
  if (dialog.loadSampleNames(explicitIndex) || dialog.name() != "Tower \"B\"") {
    return 16;
  }

  std::ofstream(explicitIndex) << R"(property var mapNames: [qsTr("one"), run(), qsTr("three")])";
  if (dialog.loadSampleNames(explicitIndex)) {
    return 17;
  }

  fs::create_symlink(index, base / "linked.qml", ec);
  if (!ec && dialog.loadSampleNames(base / "linked.qml")) {
    return 18;
  }

  dialog.reject();

  const auto extended = base / "extended";
  fs::create_directories(extended, ec);
  if (ec) {
    return 19;
  }

  std::ofstream(extended / "Map999.json") << last;
  std::ofstream(extended / "Map1000.json") << first;
  std::ofstream(extended / "Map000.json") << last;
  std::ofstream(extended / "Map0999.json") << first;
  std::ofstream(extended / "Map1001x.json") << last;
  std::ofstream(extended / "Map99999999999999999999.json") << first;
  dialog.open(extended);
  dialog.layout(area);
  if (list->count() != 2 || dialog.name() != "Map999" || dialog.map() != last) {
    return 20;
  }

  dialog.handle({.type = KeyEnd}, area);
  if (dialog.map() != first || list->currentText() != "Map1000" || dialog.loadSampleNames(explicitIndex)) {
    return 21;
  }

  dialog.reject();

  const auto library = base / "wheel-library";
  fs::create_directories(library, ec);
  if (ec) {
    return 22;
  }

  for (int id = 1; id <= 60; ++id) {
    std::ofstream(library / rpgm::files::mapName(id)) << first;
  }

  for (const auto interrupt : {MouseLeave, FocusLost}) {
    dialog.open(library);
    dialog.layout(area);
    const auto viewport = list->geometry();
    const float column = viewport.x + (viewport.width / 2);
    const float row = viewport.y + (list->rowHeight() / 2);
    const int initial = list->firstVisibleRow();
    dialog.handle({.type = MouseMove, .x = column, .y = row}, area);
    dialog.handle({.type = interrupt}, area);
    dialog.handle({.type = MouseWheel, .y = -1}, area);
    if (list->firstVisibleRow() != initial) {
      return 23;
    }

    dialog.handle({.type = MouseDown, .x = column, .y = row, .button = 1}, area);
    dialog.handle({.type = MouseUp, .x = column, .y = row, .button = 1}, area);
    dialog.handle({.type = MouseWheel, .y = -1}, area);
    if (list->firstVisibleRow() <= initial) {
      return 24;
    }

    dialog.reject();
  }

  const auto press = [&](const char* id) {
    dialog.layout(area);
    const auto* button = dynamic_cast<glacier::Widget*>(dialog.findChild(id));

    if (button == nullptr || !button->isVisible() || !button->isEnabled()) {
      return false;
    }

    const auto point = glacier::util::rectCenter(button->geometry());

    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, area);
    }

    return true;
  };

  dialog.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  dialog.open(project);

  if (!press("browse")) {
    return 25;
  }

  dialog.handle({.type = TextInput, .text = loose.string()}, area);
  dialog.handle({.type = KeyEnter}, area);

  if (!dialog.isOpen() || dialog.map() != first || list->currentText() != "North" || !press("names")) {
    return 26;
  }

  std::ofstream(explicitIndex) << R"(property var mapNames: [qsTr("Lake"), qsTr("Hill"), qsTr("Tower")])";
  dialog.handle({.type = TextInput, .text = explicitIndex.string()}, area);
  dialog.handle({.type = KeyEnter}, area);

  if (!dialog.isOpen() || list->currentText() != "Lake" || !press("cancel") || dialog.isOpen() || accepted != 2) {
    return 27;
  }

  dialog.open(loose);
  dialog.layout(area);
  const auto boundsRtl = list->geometry();
  dialog.handle({.type = MouseDown, .x = boundsRtl.x + 15, .y = boundsRtl.y + (1.5F * list->rowHeight()), .button = 1, .clicks = 2}, area);

  if (dialog.isOpen() || accepted != 3 || dialog.map() != last) {
    return 28;
  }

  return 0;
}
