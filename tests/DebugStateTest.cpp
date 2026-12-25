#include "Editor/Debug/DebugState.hpp"
#include "glacier/Glacier.hpp"

#include <chrono>
#include <thread>

int main() {
  using std::chrono_literals::operator""ms;
  using Json = nlohmann::json;
  editor::DebugState panel;
  panel.setGeometry({0, 0, 860, 560});
  auto* tree = dynamic_cast<glacier::TreeView*>(panel.findChild("state"));
  auto* refresh = dynamic_cast<glacier::PushButton*>(panel.findChild("refresh"));
  auto* apply = dynamic_cast<glacier::PushButton*>(panel.findChild("apply"));
  auto* field = dynamic_cast<glacier::LineEdit*>(panel.findChild("value"));
  auto* filter = dynamic_cast<glacier::LineEdit*>(panel.findChild("filter"));
  auto* interval = dynamic_cast<glacier::DoubleSpinBox*>(panel.findChild("interval"));
  auto* automatic = dynamic_cast<glacier::CheckBox*>(panel.findChild("auto"));
  if (!tree || !refresh || !apply || !field || !filter || !interval || !automatic || refresh->isEnabled() || apply->isEnabled()) {
    return 1;
  }

  int requests = 0;
  panel.refreshRequested.connect([&] {
    ++requests;
  });

  int edits = 0;
  std::string path;
  Json edited;
  panel.valueEdited.connect([&](std::string key, Json value) {
    ++edits;
    path = std::move(key);
    edited = std::move(value);
  });

  const auto press = [&](glacier::render::InputEventType key) {
    glacier::render::InputEvent event;
    event.type = key;
    return panel.handleEvent(event);
  };

  panel.setLive(true);
  panel.setLive(true);
  if (requests != 1 || refresh->isEnabled()) {
    return 2;
  }

  const auto dump = Json::parse(R"({
      "meta":{"objects":4,"milliseconds":1,"truncated":1},
      "globals":{"$gameActor":{"__class":"Game_Actor","a b":[31,true],"name":"Alex"},"$gameParty":{"__ref":"other"}},
      "statics":{"Graphics":{"width":816}},
      "scene":{"__class":"Scene_Map","_busy":false}
  })",
                                nullptr, false);
  panel.setDump(dump);
  if (tree->rowCount() != 5 || tree->cellText(1, 1) != "Game_Actor" || !refresh->isEnabled()) {
    return 3;
  }

  using enum glacier::render::InputEventType;
  auto click = [&](int row, float offset = 130, int clicks = 1) {
    auto rect = tree->rowRect(row);
    glacier::render::InputEvent event;
    event.type = glacier::render::InputEventType::MouseDown;
    event.button = 1;
    event.x = rect.x + offset;
    event.clicks = clicks;
    event.y = rect.y + 10;
    return panel.handleEvent(event);
  };

  if (tree->columnCount() != 2 || tree->cellText(1, 0) != "$gameActor" || !click(1) || tree->rowCount() != 5 || tree->selectedRow() != 1) {
    return 17;
  }

  if (!press(KeyRight) || tree->rowCount() != 7 || !press(KeyRight) || tree->selectedRow() != 2 || !press(KeyLeft) || tree->selectedRow() != 1) {
    return 18;
  }

  if (!press(KeyLeft) || tree->rowCount() != 5 || !click(1, 29) || tree->rowCount() != 7) {
    return 19;
  }

  if (!click(2, 130, 2) || !click(3) || field->text() != "31") {
    return 4;
  }

  field->setText("abc");
  apply->click();
  if (edits != 0) {
    return 5;
  }

  field->setText("12.5");
  panel.setDump(dump);
  if (field->text() != "12.5" || tree->selectedRow() != 3) {
    return 6;
  }

  apply->click();
  if (edits != 1 || edited != 12.5 || path != R"($gameActor["a b"][0])") {
    return 7;
  }

  click(4);
  apply->click();
  if (edits != 2 || edited != false || path != R"($gameActor["a b"][1])") {
    return 8;
  }

  click(5);
  field->setText("Lee");
  apply->click();
  if (edits != 3 || edited != "Lee" || path != "$gameActor.name") {
    return 9;
  }

  filter->setText("PaRtY");
  if (tree->rowCount() != 4 || !tree->cellText(1, 1).ends_with("other")) {
    return 10;
  }

  click(1);
  if (apply->isEnabled()) {
    return 11;
  }

  filter->setText("");
  click(tree->rowCount() - 1, 13);
  click(tree->rowCount() - 1);
  apply->click();
  if (edits != 4 || edited != true || path != "SceneManager._scene._busy") {
    return 12;
  }

  if (interval->value() != 2. || interval->minimum() != .5 || interval->maximum() != 60 || automatic->isChecked()) {
    return 13;
  }

  refresh->click();
  panel.setDump(dump);
  interval->setValue(.5);
  automatic->click();
  panel.poll();
  if (requests != 2) {
    return 14;
  }

  std::this_thread::sleep_for(510ms);
  panel.poll();
  panel.poll();
  if (requests != 3 || refresh->isEnabled()) {
    return 15;
  }

  auto large = dump;
  for (int i = 0; i < 90; ++i) {
    large["globals"]["$gameActor"]["a b"].push_back(i);
  }

  panel.setDump(large);
  if (tree->rowCount() < 90 || !click(2) || !press(KeyEnd) || tree->selectedRow() != tree->rowCount() - 1 || tree->firstVisibleRow() <= 0) {
    return 20;
  }

  const auto top = tree->firstVisibleRow();
  panel.setDump(large);
  if (tree->firstVisibleRow() != top || !press(KeyHome) || tree->selectedRow() != 0 || tree->firstVisibleRow() != 0) {
    return 21;
  }

  glacier::render::InputEvent move;
  move.type = MouseMove;
  move.x = tree->geometry().x + 40;
  move.y = tree->geometry().y + 56;
  panel.handleEvent(move);
  glacier::render::InputEvent wheel;
  wheel.type = MouseWheel;
  wheel.y = -1;
  if (!panel.handleEvent(wheel) || tree->firstVisibleRow() <= 0) {
    return 22;
  }

  panel.setLive(false);
  panel.poll();
  return tree->rowCount() == 0 && !apply->isEnabled() && requests == 3 ? 0 : 16;
}
