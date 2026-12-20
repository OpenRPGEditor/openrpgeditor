#include "Editor/Map/MapSampleDialog.hpp"
#include "Editor/Map/MapOperations.hpp"

#include <fstream>

int main(int argc, char** argv) {
  using namespace glacier;
  using enum render::InputEventType;
  namespace fs = std::filesystem;
  if (argc != 2)
    return 1;
  const fs::path base = argv[1];
  const auto samples = base / "samplemaps";
  std::error_code ec;
  fs::create_directories(samples, ec);
  if (ec)
    return 2;
  auto first = editor::MapOperations::create(8, 6);
  first["displayName"] = "Forest";
  const auto last = editor::MapOperations::create(13, 10);
  std::ofstream(samples / "Map003.json") << last;
  std::ofstream(samples / "Map002.json") << "{bad";
  std::ofstream(samples / "Map001.json") << first;
  std::ofstream(samples / "Map0000.json") << last;
  const auto project = base / "project" / "data";
  fs::create_directories(project, ec);
  if (ec)
    return 3;
  std::ofstream(project / "Map001.json") << last;
  std::ofstream(project / "MapInfos.json") << "[]";
  const Rect area{0, 0, 800, 600};
  editor::MapSampleDialog dialog;
  int accepted = 0;
  dialog.accepted.connect([&] { ++accepted; });
  dialog.open(base);
  dialog.layout(area);
  if (!dialog.isOpen() || dialog.name() != "Forest" || dialog.map() != first)
    return 4;
  dialog.handle({.type = KeyDown}, area);
  dialog.handle({.type = KeyEnter}, area);
  if (!dialog.isOpen() || !dialog.map().is_null() || accepted != 0)
    return 5;
  dialog.handle({.type = KeyEnd}, area);
  dialog.handle({.type = KeyEnter}, area);
  if (dialog.isOpen() || dialog.name() != "Map003" || dialog.map() != last || accepted != 1)
    return 6;
  dialog.open(project);
  dialog.layout(area);
  if (!dialog.map().is_null())
    return 7;
  dialog.handle({.type = KeyEscape}, area);
  if (dialog.isOpen() || accepted != 1)
    return 8;
  dialog.open(samples);
  dialog.layout(area);
  const auto controls = FocusChain(dialog).tabStops();
  if (controls.empty())
    return 9;
  const auto* list = dynamic_cast<ListWidget*>(controls.front());
  if (!list || list->count() != 3 || dialog.map() != first)
    return 10;
  const auto bounds = list->geometry();
  render::InputEvent click{.type = MouseDown};
  click.x = bounds.x + 15;
  click.y = bounds.y + 2.5f * list->rowHeight();
  click.button = 1;
  click.clicks = 2;
  dialog.handle(click, area);
  if (dialog.isOpen() || accepted != 2 || dialog.map() != last)
    return 11;
  return 0;
}
