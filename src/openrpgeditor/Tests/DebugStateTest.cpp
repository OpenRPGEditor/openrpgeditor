#include "Editor/Debug/DebugState.hpp"
#include "glacier/Glacier.hpp"

#include <chrono>
#include <thread>

int main() {
  using namespace glacier;
  using namespace std::chrono_literals;
  using Json = nlohmann::json;
  editor::DebugState panel;
  panel.setGeometry({0, 0, 860, 560});
  auto* table = dynamic_cast<TableView*>(panel.findChild("state"));
  auto* refresh = dynamic_cast<PushButton*>(panel.findChild("refresh"));
  auto* apply = dynamic_cast<PushButton*>(panel.findChild("apply"));
  auto* field = dynamic_cast<LineEdit*>(panel.findChild("value"));
  auto* filter = dynamic_cast<LineEdit*>(panel.findChild("filter"));
  auto* interval = dynamic_cast<DoubleSpinBox*>(panel.findChild("interval"));
  auto* automatic = dynamic_cast<CheckBox*>(panel.findChild("auto"));
  if (!table || !refresh || !apply || !field || !filter || !interval || !automatic || refresh->isEnabled() || apply->isEnabled())
    return 1;
  int requests = 0, edits = 0;
  std::string path;
  Json edited;
  panel.refreshRequested.connect([&] { ++requests; });
  panel.valueEdited.connect([&](std::string key, Json value) {
    ++edits;
    path = std::move(key);
    edited = std::move(value);
  });
  auto click = [&](int row) {
    auto rect = table->rowRect(row);
    render::InputEvent event;
    event.type = render::InputEventType::MouseDown;
    event.button = 1;
    event.x = rect.x + 20;
    event.y = rect.y + 10;
    return panel.handleEvent(event);
  };
  panel.setLive(true);
  panel.setLive(true);
  if (requests != 1 || refresh->isEnabled())
    return 2;
  const auto dump = Json::parse(R"({
      "meta":{"objects":4,"milliseconds":1,"truncated":1},
      "globals":{"$gameActor":{"__class":"Game_Actor","a b":[31,true],"name":"Alex"},"$gameParty":{"__ref":"other"}},
      "statics":{"Graphics":{"width":816}},
      "scene":{"__class":"Scene_Map","_busy":false}
  })",
                                nullptr, false);
  panel.setDump(dump);
  if (table->rowCount() != 5 || table->cellText(1, 1) != "Game_Actor" || !refresh->isEnabled())
    return 3;
  if (!click(1) || !click(2) || !click(3) || field->text() != "31")
    return 4;
  field->setText("abc");
  apply->click();
  if (edits != 0)
    return 5;
  field->setText("12.5");
  panel.setDump(dump);
  if (field->text() != "12.5" || table->selectedRow() != 3)
    return 6;
  apply->click();
  if (edits != 1 || edited != 12.5 || path != R"($gameActor["a b"][0])")
    return 7;
  click(4);
  apply->click();
  if (edits != 2 || edited != false || path != R"($gameActor["a b"][1])")
    return 8;
  click(5);
  field->setText("Lee");
  apply->click();
  if (edits != 3 || edited != "Lee" || path != "$gameActor.name")
    return 9;
  filter->setText("PaRtY");
  if (table->rowCount() != 4 || !table->cellText(1, 1).ends_with("other"))
    return 10;
  click(1);
  if (apply->isEnabled())
    return 11;
  filter->setText("");
  click(table->rowCount() - 1);
  click(table->rowCount() - 1);
  apply->click();
  if (edits != 4 || edited != true || path != "SceneManager._scene._busy")
    return 12;
  if (interval->value() != 2. || interval->minimum() != .5 || interval->maximum() != 60 || automatic->isChecked())
    return 13;
  refresh->click();
  panel.setDump(dump);
  interval->setValue(.5);
  automatic->click();
  panel.poll();
  if (requests != 2)
    return 14;
  std::this_thread::sleep_for(510ms);
  panel.poll();
  panel.poll();
  if (requests != 3 || refresh->isEnabled())
    return 15;
  panel.setLive(false);
  panel.poll();
  return table->rowCount() == 0 && !apply->isEnabled() && requests == 3 ? 0 : 16;
}
