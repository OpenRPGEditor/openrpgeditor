#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Database/AnimationController.hpp"
#include "Editor/Database/AnimationDetails.hpp"
#include "Editor/Database/AnimationEditor.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#define CHECK(expr)                                                                                                                                                                                    \
  if (failed(static_cast<bool>(expr), #expr, __LINE__)) {                                                                                                                                              \
    return 1;                                                                                                                                                                                          \
  }

namespace {
bool failed(bool success, const char* expression, int line) {
  if (!success) {
    std::println("Line {} failed {}", line, expression);
  }

  return !success;
}

namespace render = glacier::render;
namespace util = glacier::util;
using glacier::LineEdit;
using glacier::PushButton;
using glacier::TableView;
using glacier::Vec2;
namespace fs = std::filesystem;

struct TestProject {
  explicit TestProject(fs::path directory)
  : root(std::move(directory)) {}

  TestProject(const TestProject&) = delete;
  TestProject(TestProject&&) = delete;
  TestProject& operator=(const TestProject&) = delete;
  TestProject& operator=(TestProject&&) = delete;
  fs::path root;

  ~TestProject() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

int timelineDirection() {
  using enum render::InputEventType;
  using Json = nlohmann::ordered_json;

  editor::AnimationTimeline timeline;
  constexpr glacier::Rect area{.x = 17, .y = 11, .width = 600, .height = 144};
  timeline.setGeometry(area);
  Json record{{"id", 3}, {"soundTimings", Json::array({Json{{"frame", 1}, {"custom", "keep"}}})}, {"flashTimings", Json::array()}};
  timeline.setRecord(record);
  timeline.setFrameWidth(13);
  int edits = 0;
  timeline.trackChanged.connect([&](std::string key, Json values) {
    record.update(Json{{key, std::move(values)}});
    ++edits;
  });

  const auto button = [&](std::string_view id) {
    return dynamic_cast<PushButton*>(timeline.findChild(id));
  };
  auto* play = button("playAnimation");
  auto* previous = button("previousKey");
  auto* next = button("nextKey");
  auto* loop = button("loopPlayback");
  auto* details = button("toggleFrameDetails");
  auto* remove = button("deleteKey");
  auto* timing = button("addTiming");
  auto* flash = button("addFlash");
  CHECK(play != nullptr && previous != nullptr && next != nullptr && loop != nullptr && details != nullptr && remove != nullptr && timing != nullptr && flash != nullptr);
  const auto leftTiming = timing->geometry();
  CHECK(play->geometry().x < remove->geometry().x && leftTiming.right() < timeline.actionBounds(0, 1).x);
  const auto click = [&](PushButton* control) {
    const auto at = util::rectCenter(control->geometry());
    return timeline.handleEvent({.type = MouseDown, .x = at.x, .y = at.y, .button = 1}) && timeline.handleEvent({.type = MouseUp, .x = at.x, .y = at.y, .button = 1});
  };

  timeline.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  timeline.handleEvent({.type = MouseMove, .x = area.x, .y = area.y});
  CHECK(remove->geometry().right() <= details->geometry().x && details->geometry().right() <= loop->geometry().x);
  CHECK(loop->geometry().right() <= previous->geometry().x && previous->geometry().right() <= next->geometry().x);
  CHECK(next->geometry().right() <= play->geometry().x && area.right() - timing->geometry().x == leftTiming.right() - area.x);
  CHECK(click(loop) && timeline.looping());
  CHECK(click(next) && timeline.frame() == 1);
  CHECK(click(previous) && timeline.frame() == 0);

  // The labels change sides. The first frame remains at the physical left of the track.
  timeline.setFrameWidth(13);
  const float first = util::rectCenter(timeline.keyBounds(0, 1)).x - timeline.frameWidth();
  CHECK(first > area.x && first < util::rectCenter(area).x);
  const float rowCenter = util::rectCenter(timing->geometry()).y;
  CHECK(timeline.handleEvent({.type = MouseDown, .x = first + 13, .y = rowCenter, .button = 1}));
  CHECK(timeline.handleEvent({.type = MouseMove, .x = first + 26, .y = rowCenter, .leftButtonHeld = true}));
  CHECK(timeline.frame() == 2 && edits == 0);
  CHECK(timeline.handleEvent({.type = MouseUp, .x = first + 52, .y = rowCenter, .button = 1}));
  CHECK(edits == 1 && record.at("soundTimings").at(0).at("frame") == 4 && record.at("soundTimings").at(0).at("custom") == "keep");
  CHECK(timeline.handleEvent({.type = KeyLeft}) && timeline.frame() == 3);
  CHECK(timeline.handleEvent({.type = KeyRight}) && timeline.frame() == 4);
  // Losing a release on the disclosure must not steal the next button click.
  CHECK(timeline.handleEvent({.type = MouseDown, .x = area.right() - 6, .y = rowCenter, .button = 1}));
  CHECK(timeline.frame() == 4 && edits == 1);
  CHECK(click(flash) && record.at("flashTimings").at(0).at("frame") == 4 && edits == 2);
  CHECK(click(remove) && record.at("flashTimings").empty() && edits == 3);
  timeline.handleEvent({.type = MouseLeave});
  CHECK(!timeline.handleEvent({.type = MouseWheel, .y = -1}));

  CHECK(timeline.handleEvent({.type = MouseDown, .x = first + 52, .y = rowCenter, .button = 1}));
  CHECK(timeline.handleEvent({.type = MouseMove, .x = first + 78, .y = rowCenter, .leftButtonHeld = true}));
  CHECK(timeline.frame() == 6);
  timeline.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  timeline.handleEvent({.type = MouseUp, .x = first + 78, .y = rowCenter, .button = 1});
  CHECK(timeline.frame() == 4 && edits == 3);

  timeline.setRecord(Json{{"id", 4}, {"frames", Json::array({1, 2, 3})}, {"timings", Json::array()}});
  timeline.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  timeline.setGeometry({.x = area.x, .y = area.y, .width = 340, .height = area.height});
  timeline.setFrameWidth(13);
  CHECK(!flash->isVisible() && timing->isVisible());
  CHECK(remove->geometry().x >= area.x && play->geometry().right() <= area.x + 340);
  CHECK(remove->geometry().right() <= details->geometry().x && details->geometry().right() <= loop->geometry().x);
  CHECK(loop->geometry().right() <= previous->geometry().x && previous->geometry().right() <= next->geometry().x);
  CHECK(next->geometry().right() <= play->geometry().x);
  CHECK(timeline.handleEvent({.type = MouseDown, .x = first + 26, .y = area.y + 48, .button = 1}));
  CHECK(timeline.handleEvent({.type = MouseUp, .x = first + 26, .y = area.y + 48, .button = 1}));
  CHECK(timeline.frame() == 2 && click(timing) && record.at("timings").at(0).at("frame") == 2);
  return 0;
}

int insertFrameState() {
  using Json = nlohmann::ordered_json;

  for (const bool refresh : {true, false}) {
    editor::AnimationTimeline timeline;
    timeline.setGeometry({.x = 0, .y = 0, .width = 900, .height = 510});
    Json record = Json::parse(R"({"id":4,"frames":[[[0,0,0,100,0,0,255,0]]],"timings":[],"animation1Name":"Fire"})");

    timeline.setRecord(record, "/4");
    timeline.setRecordWriter([&](const Json&, Json next) {
      record = std::move(next);

      if (refresh) {
        timeline.setRecord(record, "/4");
      }

      return true;
    });

    timeline.setExpanded(0, true);
    timeline.setTrackVisible(0, false);
    CHECK(timeline.expanded(0) && !timeline.trackVisible(0));
    CHECK(timeline.insertFrame());
    CHECK(record.at("frames").size() == 2);
    CHECK(timeline.frame() == 1);
    CHECK(timeline.expanded(0) && !timeline.trackVisible(0));

    timeline.setRecord(record, "/5");
    CHECK(!timeline.expanded(0) && timeline.trackVisible(0));
  }

  return 0;
}

int selectionDuringWrite() {
  using Json = nlohmann::ordered_json;
  const auto fire = Json::parse(R"({"id":4,"frames":[[[0,0,0,100,0,0,255,0]]],"timings":[],"animation1Name":"Fire"})");
  auto ice = fire;
  ice.at("animation1Name") = "Ice";

  const auto checkSelection = [&](const Json& selected, auto edit) {
    editor::AnimationTimeline timeline;
    timeline.setGeometry({.x = 0, .y = 0, .width = 900, .height = 510});
    timeline.setRecord(fire, "/4");
    int notifications{};
    timeline.trackChanged.connect([&](const std::string&, const Json&) {
      ++notifications;
    });

    const auto selectNext = [&](const Json&, const auto&...) {
      timeline.setRecord(selected, "/5");
      return true;
    };

    timeline.setRecordWriter(selectNext);
    timeline.setTrackWriter(selectNext);
    CHECK(edit(timeline));
    CHECK(timeline.frame() == 0 && !timeline.expanded(0) && timeline.selectedCell() == -1 && notifications == 0);

    // Inspect the next edit's snapshot without saving another change.
    Json current;
    timeline.setRecordWriter([&](const Json& snapshot, const Json&) {
      current = snapshot;
      return false;
    });

    CHECK(!timeline.insertFrame() && current == selected);
    return 0;
  };

  // Duplicate records still belong to distinct database slots.
  for (const auto* selected : {&fire, &std::as_const(ice)}) {
    CHECK(checkSelection(*selected, [](auto& timeline) {
            return timeline.insertFrame();
          }) == 0);
    CHECK(checkSelection(*selected, [](auto& timeline) {
            return timeline.placeCell(0, 2, 4, 0) == 0;
          }) == 0);
    CHECK(checkSelection(*selected, [](auto& timeline) {
            return timeline.addKey(0);
          }) == 0);
  }

  return 0;
}

int cellSelection() {
  using enum render::InputEventType;
  editor::AnimationTimeline timeline;
  timeline.setGeometry({.x = 0, .y = 0, .width = 620, .height = 540});
  timeline.setRecord(nlohmann::ordered_json::parse(R"({"id":4,"frames":[[[0,-128,0,90,0,0,255,0],[1,128,0,90,0,0,255,0]]],"timings":[]})"));
  CHECK(timeline.selectedCell() == -1);

  const auto key = glacier::util::rectCenter(timeline.keyBounds(1, 0));
  CHECK(timeline.handleEvent({.type = MouseDown, .x = key.x, .y = key.y, .button = 1}));
  CHECK(timeline.handleEvent({.type = MouseUp, .x = key.x, .y = key.y, .button = 1}));
  CHECK(timeline.selectedCell() == 1 && !timeline.expanded(1));

  CHECK(timeline.selectCell(0) && timeline.selectedCell() == 0);
  timeline.clearCellSelection();
  CHECK(timeline.selectedCell() == -1 && timeline.expanded(0));
  return 0;
}

int repeatPlayback() {
  editor::AnimationTimeline timeline;
  using Json = nlohmann::ordered_json;
  timeline.setGeometry({.x = 0, .y = 0, .width = 600, .height = 144});
  timeline.setRecord(Json{{"frames", Json::array({1, 2, 3})}});
  timeline.setLooping(true);
  CHECK(timeline.looping());
  std::vector<int> cues;
  timeline.framesPlayed.connect([&](int first, int last) {
    for (int frame = first; frame <= last; ++frame) {
      cues.push_back(frame);
    }
  });

  const auto start = std::chrono::steady_clock::now();
  timeline.setPlaying(true);
  timeline.advance(start);
  timeline.advance(start + std::chrono::milliseconds(140));
  timeline.advance(start + std::chrono::milliseconds(140));
  CHECK(cues == std::vector<int>({0, 1, 2}));
  timeline.advance(start + std::chrono::milliseconds(201));
  timeline.advance(start + std::chrono::milliseconds(210));
  CHECK(timeline.isPlaying() && cues == std::vector<int>({0, 1, 2, 0}));
  timeline.setLooping(false);
  timeline.advance(start + std::chrono::milliseconds(500));
  CHECK(!timeline.isPlaying() && cues == std::vector<int>({0, 1, 2, 0, 1, 2}));
  timeline.setRecord(Json{{"effectName", "Fire"}});
  timeline.setLooping(true);
  timeline.setPlaying(true);
  timeline.advance(start);
  timeline.advance(start + std::chrono::milliseconds(35));
  timeline.finishPlayback();
  timeline.advance(start + std::chrono::milliseconds(50));
  CHECK(timeline.isPlaying() && timeline.frame() == 0 && cues == std::vector<int>({0, 1, 2, 0, 1, 2, 0, 1, 2, 0}));
  return 0;
}

int propertyEditing() {
  using enum render::InputEventType;
  using Json = nlohmann::ordered_json;
  std::error_code ec;
  const auto temp = fs::current_path(ec);
  CHECK(!ec);
  const auto dir = temp / std::format("ore-frame-properties-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(fs::create_directory(dir, ec));
  const TestProject fixture{dir};
  const auto data = dir / "data";
  CHECK(fs::create_directory(data, ec));
  std::ofstream(dir / "Game.rmmzproject") << "RPGMZ 1.0.0";
  const auto file = data / "Animations.json";
  const auto original = Json::parse(R"([null,
    {"id":1,"name":"Spark","scale":75,"rotation":{"z":12.5,"extension":"x"},
     "soundTimings":[{"frame":0,"se":{"name":"Ping","volume":70,"plugin":42},"other":true},{"frame":0,"se":{"name":"Two","pan":10}}],
     "flashTimings":[{"frame":0,"duration":3,"color":[1,2,3,4,99],"custom":123}]},
    {"id":2,"name":"Legacy","frames":[[null,[-1],[101,12,null,75,90,1,200,0,123]],[],[]],
     "timings":[null,{"frame":0,"se":null,"flashScope":2,"flashDuration":1,"flashColor":[6,7,8,9,{"custom":true}]},
                     {"frame":0,"se":{"name":"Cue"},"flashScope":0,"flashDuration":2,"flashColor":[255,255,255,255]}]}
    ])",
                                    nullptr, false);
  CHECK(original.is_array());
  std::ofstream(file) << original;
  editor::DatabasePageEditor view;
  view.setGeometry({.x = 10, .y = 20, .width = 850, .height = 650});
  auto& pages = view.pages();
  pages.setDirectory(data);
  view.open(9);
  auto* timeline = dynamic_cast<editor::AnimationTimeline*>(view.findChild("animationTimeline"));
  auto* records = dynamic_cast<TableView*>(view.findChild("records"));
  auto* toggle = dynamic_cast<PushButton*>(view.findChild("toggleFrameDetails"));
  auto* panel = dynamic_cast<editor::AnimationDetails*>(view.findChild("frameDetails"));
  auto* input = dynamic_cast<LineEdit*>(view.findChild("framePropertyValue"));
  CHECK(timeline != nullptr && records != nullptr && toggle != nullptr && panel != nullptr && input != nullptr);
  toggle->click();
  CHECK(panel->isVisible() && !input->isVisible() && !pages.isModified());

  const auto find = [&](std::string_view group, std::string_view label) {
    int row = 0;
    for (const auto& head : panel->roots()) {
      if (head.label == group) {
        for (std::size_t index = 0; index < head.children.size(); ++index) {
          if (head.children.at(index).label == label) {
            return row + static_cast<int>(index) + 1;
          }
        }

        return -1;
      }

      row += 1 + (head.expanded ? static_cast<int>(head.children.size()) : 0);
    }

    return -1;
  };

  const auto click = [&](std::string_view group, std::string_view label, bool dragOff = false) {
    const int row = find(group, label);
    if (row < 0) {
      return false;
    }

    if (!timeline->scrollToProperty(row)) {
      return false;
    }

    const auto box = panel->fieldBounds(row);
    Vec2 pos{.x = box.x + (box.width * .7F), .y = util::rectCenter(box).y};
    const bool pressed = view.handle({.type = MouseDown, .x = pos.x, .y = pos.y, .button = 1}, pos);
    if (dragOff) {
      pos = {};
    }

    return pressed && view.handle({.type = MouseUp, .x = pos.x, .y = pos.y, .button = 1}, pos);
  };

  const auto enter = [&](std::string value) {
    return input->isVisible() && view.handle({.type = TextInput, .text = std::move(value)}, {}) && view.handle({.type = KeyEnter}, {});
  };

  CHECK(click("Flash 1", "Duration", true) && !input->isVisible() && !pages.isModified());
  CHECK(click("Flash 1", "Duration") && enter("10"));
  auto expected = original;
  expected.at(1).at("flashTimings").at(0).at("duration") = 10;
  CHECK(!input->isVisible() && pages.document().dump() == expected.dump() && pages.isModified());
  CHECK(pages.undo() && !pages.isModified());
  view.refresh();
  CHECK(pages.document() == original && pages.undo(true));
  view.refresh();
  CHECK(pages.document() == expected && pages.undo());
  view.refresh();

  CHECK(click("Sound 2", "Pan") && enter("110"));
  CHECK(input->isVisible() && !pages.isModified());
  CHECK(view.handle({.type = KeyEscape}, {}) && !input->isVisible());
  CHECK(click("Sound 2", "Start frame") && input->text() == "1" && enter("3"));
  expected = original;
  expected.at(1).at("soundTimings").at(1).at("frame") = 2;
  CHECK(timeline->frame() == 2 && pages.document().dump() == expected.dump());
  CHECK(pages.undo() && !pages.isModified());
  view.refresh();
  timeline->setFrame(0);
  const auto setFlash = [&](std::string_view group, int red) {
    if (!click(group, "Initial color") || input->isVisible()) {
      return false;
    }

    auto* dialog = view.commandEditor();
    if (dialog == nullptr || !dialog->isOpen()) {
      return false;
    }

    dialog->layout({.width = 850, .height = 650});
    for (int channel = 0; channel < 4; ++channel) {
      auto* spin = dynamic_cast<glacier::SpinBox*>(dialog->findChild(std::format("field{}", channel)));
      if (spin == nullptr || !spin->isVisible() || spin->minimum() != 0 || spin->maximum() != 255) {
        return false;
      }

      spin->setValue(channel == 0 ? red : 4 - channel);
    }

    return !pages.isModified();
  };

  CHECK(setFlash("Flash 1", 256));
  auto* flash = view.commandEditor();
  CHECK(flash->command().at("parameters") == Json::array({Json::array({255, 3, 2, 1})}));
  flash->reject();
  CHECK(pages.document() == original && !pages.canUndo());
  CHECK(setFlash("Flash 1", 4));
  auto* acceptFlash = dynamic_cast<PushButton*>(view.commandEditor()->findChild("ok"));
  CHECK(acceptFlash != nullptr && acceptFlash->isEnabled());
  acceptFlash->click();
  expected = original;
  expected.at(1).at("flashTimings").at(0).at("color") = Json::array({4, 3, 2, 1, 99});
  CHECK(pages.document().dump() == expected.dump() && pages.undo());
  view.refresh();

  auto* animations = dynamic_cast<editor::AnimationEditor*>(view.findChild("animationEditor"));
  CHECK(animations != nullptr);
  const auto openSound = [&](std::string_view group) -> editor::AudioPicker* {
    if (!click(group, "Sound Effect")) {
      return nullptr;
    }

    return dynamic_cast<editor::AudioPicker*>(animations->activeDialog());
  };

  CHECK(find("Flash 1", "Sound Effect") < 0);
  auto* sound = openSound("Sound 1");
  CHECK(sound && sound->audio().at("name") == "Ping" && view.editingEffects());
  auto* volume = dynamic_cast<glacier::SpinBox*>(sound->findChild("volume"));
  CHECK(volume && volume->value() == 70);
  volume->setValue(45);
  CHECK(pages.document() == original && animations->handle({.type = KeyEscape}, view.geometry()));
  CHECK(!view.editingEffects() && pages.document() == original);
  sound = openSound("Sound 1");
  CHECK(sound && volume->value() == 70);
  volume->setValue(45);
  sound->accept();
  expected = original;
  expected.at(1).at("soundTimings").front().at("se").at("volume") = 45;
  CHECK(!view.editingEffects() && pages.document() == expected);
  CHECK(pages.undo() && pages.document() == original && pages.undo(true) && pages.document() == expected && pages.undo());
  view.refresh();
  sound = openSound("Sound 1");
  CHECK(sound && pages.reload());
  volume->setValue(33);
  sound->accept();
  CHECK(pages.document() == original && !pages.canUndo());
  view.refresh();

  CHECK(click("Sound 1", "Filename") && pages.reload() && enter("Stale"));
  CHECK(!input->isVisible() && pages.document() == original && !pages.canUndo());
  CHECK(click("Sound 1", "Filename") && enter("Fresh"));
  CHECK(pages.document().at(1).at("soundTimings").front().at("se").at("name") == "Fresh");
  CHECK(pages.undo() && pages.document() == original);
  view.refresh();

  CHECK(click("Sound 1", "Filename") && enter("../Outside"));
  CHECK(!pages.isModified());
  CHECK(click("Sound 1", "Filename") && pages.set("/1/name", "Renamed") && enter("Chimes/Ping"));
  expected = original;
  expected.at(1).at("name") = "Renamed";
  expected.at(1).at("soundTimings").at(0).at("se").at("name") = "Chimes/Ping";
  CHECK(pages.document().dump() == expected.dump() && pages.undo() && pages.undo() && !pages.isModified());
  view.refresh();
  CHECK(click("Sound 1", "Volume") && pages.set("/1/soundTimings/0/se/volume", 55));
  CHECK(enter("60") && pages.document().at(1).at("soundTimings").at(0).at("se").at("volume") == 55);
  CHECK(pages.undo() && !pages.isModified());
  view.refresh();
  CHECK(click("Particle effect", "Rotation Z") && enter("-7.25"));
  expected = original;
  expected.at(1).at("rotation").at("z") = -7.25;
  CHECK(pages.document().dump() == expected.dump() && pages.undo());
  view.refresh();

  records->setSelectedRow(1);
  timeline->setFrame(0);
  CHECK(pages.reload());
  CHECK(timeline->placeCell(2, 5, 12, 14) == -1 && pages.document() == original && !pages.canUndo());
  CHECK(timeline->placeCell(2, 5, 12, 14) == 2 && pages.undo());
  view.refresh();
  // An unnamed inline cell retains the asset selector even when optional coordinates are missing.
  const int sheet = find("Cell 3", "Sheet");
  CHECK(sheet >= 0 && panel->cellText(sheet, 1) == "None");
  const int missing = find("Cell 3", "Y");
  CHECK(missing >= 0 && panel->cellText(missing, 1) == "—");
  CHECK(timeline->scrollToProperty(missing) && !panel->editableAt(util::rectCenter(panel->fieldBounds(missing))));
  CHECK(timeline->actions().rows().front().label == "Cell 3" && !pages.isModified());
  sound = openSound("Flash 2");
  CHECK(sound != nullptr && sound->audio().at("name").get_ref<const std::string&>().empty() && volume->value() == 100);
  volume->setValue(25);
  sound->accept();
  CHECK(!view.editingEffects() && pages.document() == original && !pages.canUndo());
  sound = openSound("Flash 2");
  CHECK(sound != nullptr && volume->value() == 100 && animations->handle({.type = KeyEscape}, view.geometry()));
  CHECK(!view.editingEffects() && pages.document() == original);

  sound = openSound("Sound 3");
  CHECK(sound && sound->audio().at("name") == "Cue");
  auto* pan = dynamic_cast<glacier::SpinBox*>(sound->findChild("pan"));
  CHECK(pan != nullptr);
  pan->setValue(-32);
  sound->accept();
  expected = original;
  expected.at(2).at("timings").at(2).at("se").emplace("pan", -32);
  CHECK(pages.document() == expected && pages.undo() && pages.document() == original);
  view.refresh();
  CHECK(click("Sound 3", "Scope") && find("Flash 3", "Duration") >= 0);
  expected = original;
  expected.at(2).at("timings").at(2).at("flashScope") = 1;
  CHECK(pages.document().dump() == expected.dump() && pages.undo());
  view.refresh();
  CHECK(setFlash("Flash 2", 21));
  auto* acceptColor = dynamic_cast<PushButton*>(view.commandEditor()->findChild("ok"));
  CHECK(acceptColor != nullptr && acceptColor->isEnabled());
  acceptColor->click();
  expected = original;
  expected.at(2).at("timings").at(1).at("flashColor") = Json::array({21, 3, 2, 1, Json{{"custom", true}}});
  CHECK(pages.document().dump() == expected.dump() && pages.undo() && pages.document() == original);
  CHECK(pages.undo(true) && pages.document() == expected && pages.undo());
  view.refresh();

  CHECK(click("Flash 2", "Duration") && enter("8"));
  CHECK(click("Cell 3", "Mirror") && click("Cell 3", "X") && enter("-22"));
  expected = original;
  expected.at(2).at("timings").at(1).at("flashDuration") = 8;
  expected.at(2).at("frames").at(0).at(2).at(5) = 0;
  expected.at(2).at("frames").at(0).at(2).at(1) = -22;
  CHECK(pages.document().dump() == expected.dump());
  CHECK(pages.save() && !pages.isModified() && Json::parse(std::ifstream(file), nullptr, false).dump() == expected.dump());

  editor::record::AnimationController controller(pages);
  for (const bool absent : {false, true}) {
    auto source = expected;
    if (absent) {
      auto& timing = source.at(2).at("timings").at(1);
      timing.erase("se");
      CHECK(pages.set("/2/timings/1", timing));
    }

    static_cast<void>(controller.select("/2"));
    CHECK(!controller.beginSound(0, nullptr) && !controller.beginSound(3, nullptr));
    const auto initial = controller.beginSound(1, nullptr);
    CHECK(initial && initial->at("name").get_ref<const std::string&>().empty());
    auto assigned = *initial;
    assigned.at("name") = "Bell";
    CHECK(controller.acceptSound(assigned, *initial));
    auto changed = source;
    changed.at(2).at("timings").at(1).update(Json{{"se", assigned}});
    CHECK(pages.document().dump() == changed.dump() && pages.undo() && pages.document().dump() == source.dump());
    CHECK(pages.undo(true) && pages.document() == changed && pages.undo());
  }

  return 0;
}

int editorIntegration() {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::ordered_json;
  std::error_code ec;
  const auto temp = fs::current_path(ec);
  CHECK(!ec);
  const auto dir = temp / std::format("ore-animation-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(fs::create_directory(dir, ec));
  const TestProject fixture{dir};
  const auto data = dir / "data";
  CHECK(fs::create_directory(data, ec));
  std::ofstream(dir / "Game.rmmzproject") << "RPGMZ 1.0.0";
  const auto file = data / "Animations.json";
  const auto original = Json::parse(
      R"([null,{"id":1,"name":"Spark","soundTimings":[{"frame":0,"custom":42}],"flashTimings":[]},{"id":2,"name":"Legacy","frames":[[],[],[],[]],"timings":[]},{"id":3,"name":"Blank","frames":[],"custom":42}])",
      nullptr, false);
  std::ofstream(file) << original;
  std::ofstream(data / "Classes.json") << R"([null,{"id":1,"name":"Mage"}])";
  editor::DatabasePageEditor view;
  view.setGeometry({.x = 10, .y = 20, .width = 850, .height = 520});
  auto& pages = view.pages();
  pages.setDirectory(data);
  view.open(9);
  auto* timeline = dynamic_cast<editor::AnimationTimeline*>(view.findChild("animationTimeline"));
  auto const* value = dynamic_cast<glacier::LineEdit*>(view.findChild("value"));
  auto const* records = dynamic_cast<glacier::TableView*>(view.findChild("records"));
  auto* fields = dynamic_cast<glacier::TreeView*>(view.findChild("fields"));
  CHECK(timeline && timeline->isVisible() && value && records && fields);
  auto* advanced = dynamic_cast<glacier::CheckBox*>(view.findChild("advanced"));
  CHECK(advanced && advanced->isVisible() && !advanced->isChecked() && !fields->isVisible());
  advanced->click();
  const auto bounds = timeline->geometry();
  CHECK(records->geometry().bottom() < bounds.y && fields->geometry().bottom() < bounds.y && bounds.bottom() <= view.geometry().bottom());
  timeline->setFrameWidth(13);
  const auto firstKey = util::rectCenter(timeline->keyBounds(0, 0));
  const auto send = [&](render::InputEventType type, int frame, int clicks = 1) {
    const Vec2 point{.x = firstKey.x + (timeline->frameWidth() * static_cast<float>(frame)), .y = firstKey.y};
    return view.handle({.type = type, .x = point.x, .y = point.y, .button = 1, .clicks = clicks, .leftButtonHeld = type != MouseUp}, point);
  };

  CHECK(send(MouseDown, 0) && send(MouseMove, 5));
  CHECK(pages.reload() && send(MouseUp, 5));
  CHECK(pages.document() == original && !pages.canUndo());
  CHECK(send(MouseDown, 0) && send(MouseMove, 5));
  CHECK(pages.set("/1/soundTimings/0/custom", 77));
  CHECK(send(MouseUp, 5));
  const auto& timing = pages.document().at(1).at("soundTimings").front();
  CHECK(timing.at("custom") == 77 && timing.at("frame") == 0);
  CHECK(pages.undo() && !pages.currentModified());
  view.refresh();

  CHECK(send(MouseDown, 0) && send(MouseMove, 4));
  CHECK(pages.set("/1/name", "Updated"));
  CHECK(send(MouseUp, 4));
  CHECK(pages.document().at(1).at("name") == "Updated" && pages.document().at(1).at("soundTimings").front().at("frame") == 4);
  CHECK(pages.undo() && pages.document().at(1).at("name") == "Updated");
  CHECK(pages.undo() && !pages.currentModified());
  view.refresh();

  CHECK(send(MouseDown, 0) && send(MouseUp, 0));
  CHECK(pages.set("/1/soundTimings/0/frame", 2));
  CHECK(!timeline->deleteKey() && pages.document().at(1).at("soundTimings").front().at("frame") == 2);
  CHECK(pages.undo() && !pages.currentModified());
  view.refresh();

  CHECK(pages.set("/1/flashTimings", Json::array({Json{{"frame", 3}}})));
  CHECK(!timeline->addKey(1) && pages.document().at(1).at("flashTimings").size() == 1);
  CHECK(pages.undo() && !pages.currentModified());
  view.refresh();

  CHECK(send(MouseDown, 0));
  CHECK(fields->rowLabel(fields->selectedRow()) == "Frame" && value->text() == "0");
  CHECK(send(MouseMove, 5) && !pages.currentModified());
  CHECK(send(MouseUp, 5) && pages.currentModified() && value->text() == "5");
  CHECK(pages.document().at(1).at("soundTimings").at(0).at("custom") == 42);
  CHECK(pages.undo() && !pages.currentModified());
  view.refresh();
  CHECK(value->text() == "0" && pages.undo(true));
  view.refresh();
  CHECK(value->text() == "5");
  CHECK(send(MouseDown, 6, 2));
  CHECK(pages.document().at(1).at("soundTimings").size() == 2);
  CHECK(view.handle({.type = KeyDelete}, {}));
  CHECK(pages.document().at(1).at("soundTimings").size() == 1);
  auto const row = glacier::util::rectCenter(records->rowRect(1));
  CHECK(view.handle({.type = MouseDown, .x = row.x, .y = row.y, .button = 1}, row));
  CHECK(timeline->frame() == 0 && !timeline->addKey(1));
  CHECK(send(MouseDown, 2, 2));
  CHECK(pages.document().at(2).at("timings").at(0).at("frame") == 2 && pages.save());
  CHECK(!pages.currentModified() && Json::parse(std::ifstream(file), nullptr, false) == pages.document());
  const auto blank = glacier::util::rectCenter(records->rowRect(2));
  CHECK(view.handle({.type = MouseDown, .x = blank.x, .y = blank.y, .button = 1}, blank));
  auto* insert = dynamic_cast<glacier::PushButton*>(timeline->findChild("insertFrame"));
  auto* add = dynamic_cast<glacier::PushButton*>(timeline->findChild("addTiming"));
  CHECK(insert && insert->isEnabled() && add && !add->isEnabled());
  const auto click = [&](glacier::PushButton* button) {
    const auto point = glacier::util::rectCenter(button->geometry());
    return view.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, point) && view.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, point);
  };

  CHECK(click(insert));
  CHECK(add->isEnabled() && timeline->frame() == 0 && pages.document().at(3).at("frames") == Json::array({Json::array()}));
  CHECK(click(add));
  CHECK(pages.document().at(3).at("timings").front().at("frame") == 0);
  CHECK(pages.undo() && !pages.document().at(3).contains("timings"));
  CHECK(pages.undo() && pages.document().at(3) == original.at(3) && !pages.currentModified());
  view.refresh();
  CHECK(!add->isEnabled() && click(insert) && click(add));
  CHECK(pages.document().at(3).at("custom") == 42 && pages.save());
  CHECK(Json::parse(std::ifstream(file), nullptr, false) == pages.document());

  timeline->setPlaying(true);
  view.filter("unmatched", true);
  CHECK(!timeline->isVisible() && !timeline->isPlaying());
  view.filter("", true);
  CHECK(timeline->isVisible());
  view.open(1);
  CHECK(!timeline->isVisible() && records->geometry().bottom() > bounds.y);
  const auto system = data / "System.json";
  std::ofstream(system) << R"({"title1Name":"Sky","title2Name":"Frame","battleback1Name":"Grass","battleback2Name":"Forest","gameTitle":"Test","custom":42})";
  view.open(12);
  CHECK(advanced && advanced->isVisible() && !advanced->isChecked() && !fields->isVisible());
  advanced->click();
  CHECK(fields->isVisible());
  auto* images = dynamic_cast<glacier::PushButton*>(view.findChild("add"));
  CHECK(images && !images->isEnabled());
  std::vector<std::string> request;
  view.imagePairRequested.connect([&](const auto& directory1, const auto& directory2, const auto& first, const auto& second) {
    request = {directory1, directory2, first, second};
  });

  auto const choose = [&](std::string_view label) {
    request.clear();
    for (int row = 0; row < fields->rowCount(); ++row) {
      if (fields->rowLabel(row) != label) {
        continue;
      }

      fields->setSelectedRow(row);
      const auto point = glacier::util::rectCenter(images->geometry());
      return view.handle({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, point) && request.empty() && view.handle({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, point);
    }

    return false;
  };

  CHECK(choose("Title2 Name"));
  CHECK(request == std::vector<std::string>({"titles1", "titles2", "Sky", "Frame"}));
  CHECK(!pages.isModified());
  view.setImagePair("Night", "");
  CHECK(pages.currentModified() && pages.document().at("title1Name") == "Night" && pages.document().at("title2Name").get_ref<const std::string&>().empty());
  CHECK(pages.undo() && !pages.currentModified() && pages.document().at("title1Name") == "Sky" && pages.document().at("title2Name") == "Frame");
  CHECK(pages.undo(true));
  view.refresh();
  CHECK(choose("Title1 Name") && request == std::vector<std::string>({"titles1", "titles2", "Night", ""}));
  CHECK(choose("Battleback1 Name"));
  CHECK(request == std::vector<std::string>({"battlebacks1", "battlebacks2", "Grass", "Forest"}));
  view.setImagePair("Sand", "Ruins");
  CHECK(choose("Battleback2 Name") && request == std::vector<std::string>({"battlebacks1", "battlebacks2", "Sand", "Ruins"}));
  CHECK(pages.document().at("title1Name") == "Night" && pages.document().at("custom") == 42);
  CHECK(pages.save() && Json::parse(std::ifstream(system), nullptr, false) == pages.document());
  view.open(1);
  view.setImagePair("Unexpected", "Change");
  CHECK(!pages.isModified() && !images->isEnabled());
  return 0;
}
} // namespace

int main(int argc, char* const* argv) {
  CHECK(timelineDirection() == 0);
  CHECK(insertFrameState() == 0);
  CHECK(selectionDuringWrite() == 0);
  CHECK(cellSelection() == 0);
  CHECK(repeatPlayback() == 0);
  CHECK(propertyEditing() == 0);
  CHECK(editorIntegration() == 0);
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  editor::AnimationTimeline timeline;
  std::vector<int> played;
  timeline.framesPlayed.connect([&](int first, int last) {
    for (int frame = first; frame <= last; ++frame) {
      played.push_back(frame);
    }
  });

  timeline.setGeometry({.x = 0, .y = 0, .width = 600, .height = 144});
  Json record = {{"id", 4}, {"soundTimings", Json::array({Json{{"frame", 0}, {"custom", "retained"}, {"se", {{"name", "Wind"}}}}})}, {"flashTimings", Json::array()}};
  int edits = 0;
  timeline.trackChanged.connect([&](std::string key, Json data) {
    ++edits;
    record.update(Json{{key, std::move(data)}});
    timeline.setRecord(record);
  });

  timeline.setRecord(record);
  timeline.setFrameWidth(13);
  const float firstKey = util::rectCenter(timeline.keyBounds(0, 0)).x;
  const auto mouse = [&](glacier::render::InputEventType type, int frame, float rowCenter, int clicks = 1) {
    return timeline.handleEvent({.type = type, .x = firstKey + (timeline.frameWidth() * static_cast<float>(frame)), .y = rowCenter, .button = 1, .clicks = clicks, .leftButtonHeld = type != MouseUp});
  };

  CHECK(mouse(MouseDown, 0, 80));
  CHECK(mouse(MouseMove, 3, 80));
  CHECK(timeline.frame() == 3 && edits == 0);
  CHECK(mouse(MouseUp, 4, 80));
  CHECK(edits == 1 && record.at("soundTimings").at(0).at("frame") == 4);
  CHECK(record.at("soundTimings").at(0).at("custom") == "retained");
  CHECK(record.at("soundTimings").at(0).at("se").at("name") == "Wind");
  CHECK(mouse(MouseDown, 4, 80));
  CHECK(mouse(MouseMove, 6, 80));
  CHECK(timeline.handleEvent({.type = KeyEscape}));
  CHECK(timeline.frame() == 4 && edits == 1);
  CHECK(mouse(MouseDown, 6, 48));
  CHECK(mouse(MouseUp, 8, 48));
  CHECK(timeline.frame() == 8 && edits == 1);
  CHECK(mouse(MouseDown, 8, 120, 2));
  CHECK(record.at("flashTimings").at(0).at("duration") == 30);
  CHECK(timeline.addKey(1));
  CHECK(record.at("flashTimings").size() == 2);
  CHECK(mouse(MouseDown, 8, 120));
  CHECK(mouse(MouseUp, 9, 120));
  CHECK(record.at("flashTimings").at(0).at("frame") == 9);
  CHECK(record.at("flashTimings").at(1).at("frame") == 8);
  CHECK(timeline.handleEvent({.type = KeyDelete}));
  CHECK(record.at("flashTimings").size() == 1);
  CHECK(timeline.handleEvent({.type = KeyEnd}));
  CHECK(timeline.frame() == 998 && played.empty());
  timeline.setPlaying(true);
  const auto start = std::chrono::steady_clock::now();
  timeline.advance(start);
  timeline.advance(start + std::chrono::milliseconds(100));
  CHECK(timeline.frame() == 6);
  timeline.setPlaying(false);
  timeline.advance(start + std::chrono::seconds(1));
  CHECK(timeline.frame() == 6);
  CHECK(played == std::vector<int>({0, 1, 2, 3, 4, 5, 6}));
  timeline.setPlaying(true);
  CHECK(played.size() == 7);
  timeline.finishPlayback();
  CHECK(!timeline.isPlaying() && timeline.frame() == 6);
  timeline.setPlaying(true);
  CHECK(timeline.frame() == 0 && played.size() == 8 && played.back() == 0);
  timeline.setPlaying(false);
  played.clear();
  record = {{"id", 2}, {"frames", Json::array({1, 2, 3, 4, 5})}, {"timings", Json::array()}};
  timeline.setRecord(record);
  CHECK(timeline.frame() == 0);
  CHECK(timeline.addKey(0));
  CHECK(!timeline.addKey(1));
  CHECK(record.at("timings").at(0).at("flashScope") == 0);
  CHECK(record.at("timings").at(0).at("se").at("volume") == 90);
  timeline.setPlaying(true);
  timeline.advance(start);
  timeline.advance(start + std::chrono::milliseconds(140));
  CHECK(timeline.frame() == 2);
  timeline.advance(start + std::chrono::seconds(1));
  CHECK(!timeline.isPlaying() && timeline.frame() == 4);
  CHECK(played == std::vector<int>({0, 1, 2, 3, 4}));
  record = {{"id", 3}, {"frames", Json::array()}};
  timeline.setRecord(record);
  const auto* add = dynamic_cast<glacier::PushButton*>(timeline.findChild("addTiming"));
  const int unchanged = edits;
  CHECK(!timeline.addKey(0));
  CHECK(add && !add->isEnabled() && !record.contains("timings") && edits == unchanged);
  record.at("frames").push_back(Json::array());
  timeline.setRecord(record);
  CHECK(add->isEnabled() && timeline.addKey(0));
  CHECK(record.at("timings").size() == 1 && record.at("timings").front().at("frame") == 0);
  CHECK(timeline.deleteKey() && record.at("timings").empty());
  record.at("timings") = "invalid";
  timeline.setRecord(record);
  CHECK(!timeline.addKey(0));
  CHECK(!timeline.deleteKey());
  CHECK(record.at("timings") == "invalid");
  for (int i = 1; i < argc; ++i) {
    std::ifstream file(argv[i]);
    auto const animations = Json::parse(file, nullptr, false);
    CHECK(animations.is_array());
    for (const auto& animation : animations) {
      if (!animation.is_object()) {
        continue;
      }

      record = animation;
      timeline.setRecord(record);
      timeline.setFrame(0);
      CHECK(timeline.addKey(0));
      CHECK(timeline.deleteKey());
      CHECK(record == animation);
    }
  }

  return 0;
}
