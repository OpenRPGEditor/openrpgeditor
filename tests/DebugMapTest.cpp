#include "Editor/Debug/DebugMap.hpp"
#include "Editor/Debug/DebugMapProperties.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void require(bool result, std::source_location at = std::source_location::current()) {
  if (!result) {
    std::fprintf(stderr, "Debugger map test failed at %s:%u\n", at.file_name(), at.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::json;
  editor::debug::DebugMapProperties model;
  Json nested = 1;
  for (int depth = 0; depth < 12; ++depth) {
    nested = Json::array({nested});
  }

  const Json metadata = {{"__proto__", 7}, {"constructor", 3}, {"prototype", 9}, {"deep", nested}, {"quote\"key", {{"__ref", "seen"}}}};
  require(model.refresh(5, metadata, -1).row == -1);
  require(model.rows().size() == 1 && model.rows().front().path == R"($gameMap._events[5]["quote\"key"])");
  Json wide = Json::array();
  for (int index = 0; index < 4100; ++index) {
    wide.push_back(index);
  }

  require(model.refresh(5, {{"list", wide}}, -1).row == -1);
  require(model.rows().size() == 4096 && model.rows().back().label == "list[4095]");
  editor::DebugMap map;
  map.setGeometry({20, 40, 700, 540});
  int requested = 0;
  int requests = 0;
  map.passabilityRequested.connect([&](int id) {
    requested = id;
    ++requests;
  });

  int selected = 0;
  map.selectionChanged.connect([&](int id) {
    selected = id;
  });

  std::string path;
  Json value;
  map.valueEdited.connect([&](std::string p, Json v) {
    path = std::move(p);
    value = std::move(v);
  });

  auto snapshot = Json::parse(R"({"mapId":3,"width":80,"height":40,"name":"Mines","player":{"x":38,"y":20,"dir":6},
    "events":[{"id":1,"name":"Guard","rx":38.25,"ry":20,"page":0},{"id":4,"x":10,"y":15,"running":true}]})",
                              nullptr, false);
  map.setMap(snapshot);
  require(requested == 3 && map.mapId() == 3 && map.tileRect(0, 0).width == 8);
  map.setMap(snapshot);
  require(requests == 1 && !map.hasPassability());
  map.setPassability({{"mapId", 4}, {"tiles", std::string(3200, '.')}});
  map.setPassability({{"mapId", 3}, {"tiles", std::string(3200, '!')}});
  map.setPassability({{"mapId", 3}, {"tiles", "."}});
  require(!map.hasPassability());
  map.setPassability({{"mapId", 3}, {"tiles", std::string(3200, '#')}});
  require(map.hasPassability());
  const auto send = [&](glacier::render::InputEventType type, glacier::Vec2 p, int button = 1) {
    return map.handleEvent({.type = type, .x = p.x, .y = p.y, .button = button});
  };

  const auto eventPoint = glacier::util::rectCenter(map.tileRect(38.25f, 20));
  require(send(MouseMove, eventPoint));
  require(map.handleEvent({.type = MouseWheel, .y = 4, .control = true}));
  const auto zoomed = glacier::util::rectCenter(map.tileRect(38.25f, 20));
  require(glacier::util::abs(zoomed.x - eventPoint.x) < .01f && glacier::util::abs(zoomed.y - eventPoint.y) < .01f);
  require(send(MouseDown, eventPoint, 3));
  require(send(MouseMove, eventPoint + glacier::Vec2{40, 30}));
  require(send(MouseUp, eventPoint + glacier::Vec2{40, 30}, 3));
  require(glacier::util::abs(glacier::util::rectCenter(map.tileRect(38.25f, 20)).x - zoomed.x - 40) < .01f);
  const auto press = [&](const char* id) {
    auto* button = dynamic_cast<glacier::AbstractButton*>(map.findChild(id));
    require(button && button->isVisible() && button->isEnabled());
    const auto center = glacier::util::rectCenter(button->geometry());
    require(send(MouseDown, center));
    send(MouseUp, center);
  };

  const auto cancel = [&](const char* id) {
    const auto* button = dynamic_cast<glacier::AbstractButton*>(map.findChild(id));
    require(button != nullptr && button->isEnabled() && button->isVisible());
    const auto center = glacier::util::rectCenter(button->geometry());
    require(send(MouseDown, center) && button->isPressed());
    send(MouseUp, {.x = -1, .y = -1});
    require(!button->isPressed());
    require(send(MouseDown, center));
    map.handleEvent({.type = FocusLost});
    send(MouseUp, center);
    require(!button->isPressed());
  };

  press("actual");
  for (const auto* id : {"zoomOut", "zoomIn", "fit", "follow"}) {
    cancel(id);
    require(map.tileRect(0, 0).width == 48);
  }

  press("zoomIn");
  require(map.tileRect(0, 0).width == 60);
  cancel("actual");
  require(map.tileRect(0, 0).width == 60);
  press("zoomOut");
  require(map.tileRect(0, 0).width == 48);
  press("follow");
  const auto player = glacier::util::rectCenter(map.tileRect(38, 20));
  snapshot["player"]["x"] = 50;
  map.setMap(snapshot);
  require(glacier::util::rectCenter(map.tileRect(50, 20)) == player);
  press("fit");
  require(map.tileRect(0, 0).width == 8);
  require(send(MouseDown, eventPoint));
  send(MouseMove, eventPoint + glacier::Vec2{20, 0});
  send(MouseUp, eventPoint);
  require(!map.selectedEvent());
  require(send(MouseDown, eventPoint) && send(MouseUp, eventPoint));
  require(map.selectedEvent() == 1 && selected == 1);
  auto* properties = dynamic_cast<glacier::TableView*>(map.findChild("eventProperties"));
  auto* edit = dynamic_cast<glacier::LineEdit*>(map.findChild("eventValue"));
  require(properties && edit);
  map.setSelection(4, {{"wrong", true}});
  require(properties->rowCount() == 0);
  const Json details = {{"__class", "Game_Event"}, {"_nested", Json::array({10, true})}, {"text", "Hello"}};
  map.setSelection(1, details);
  require(properties->rowCount() == 3);
  const auto choose = [&](int row) {
    const auto center = glacier::util::rectCenter(properties->rowRect(row));
    require(send(MouseDown, center));
    send(MouseUp, center);
    require(properties->selectedRow() == row);
  };

  choose(0);
  require(edit->text() == "10");
  cancel("deselect");
  require(map.selectedEvent() == 1);
  const auto replace = [&](const std::string& input) {
    const auto center = glacier::util::rectCenter(edit->geometry());
    require(send(MouseDown, center));
    send(MouseUp, center);
    require(map.handleEvent({.type = KeySelectAll}));
    require(map.handleEvent({.type = TextInput, .text = input}));
    require(edit->text() == input);
  };

  cancel("applyEvent");
  require(path.empty());
  replace("false");
  press("applyEvent");
  require(path.empty());
  replace("42");
  require(map.handleEvent({.type = KeyUndo}) && edit->text() == "false");
  require(map.handleEvent({.type = KeyRedo}) && edit->text() == "42");
  auto reordered = details;
  reordered.emplace("A", 12);
  map.setSelection(1, reordered);
  require(properties->selectedRow() == 1 && edit->text() == "42");
  const auto* apply = dynamic_cast<glacier::AbstractButton*>(map.findChild("applyEvent"));
  require(apply != nullptr);
  const auto target = glacier::util::rectCenter(apply->geometry());
  require(send(MouseDown, target));
  map.setSelection(1, details);
  require(send(MouseUp, target));
  require(path == "$gameMap._events[1][\"_nested\"][0]" && value == 42);
  choose(1);
  require(!edit->isEnabled());
  press("applyEvent");
  require(value == false);
  choose(2);
  require(edit->text() == "Hello");
  replace("42");
  require(map.handleEvent({.type = KeyEnter}));
  require(value == "42");
  require(send(MouseDown, target));
  map.setSelection(1, {{"text", true}});
  send(MouseUp, target);
  require(value == "42" && !edit->isEnabled());
  press("deselect");
  require(selected == 0 && !properties->isVisible());
  map.selectEvent(4);
  snapshot["mapId"] = 5;
  map.setMap(snapshot);
  require(!selected && !map.hasPassability() && requested == 5 && requests == 2);
  snapshot["width"] = 0;
  map.setMap(snapshot);
  require(!map.mapId() && !send(MouseDown, eventPoint));
}
