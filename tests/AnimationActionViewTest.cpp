#include "Editor/Database/AnimationActions.hpp"
#include "Editor/Database/AnimationDetails.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Graphics/EffectLifetime.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"

#include "Editor/Graphics/AnimationPlayback.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include <chrono>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>

namespace {
using Json = nlohmann::ordered_json;
using Kind = editor::AnimationActions::Kind;
using glacier::Vec2;
using glacier::util::rectCenter;
namespace render = glacier::render;

bool failed(bool success, const std::source_location& where = std::source_location::current()) {
  if (!success) {
    std::println("Animation action check failed at {} on line {}", where.file_name(), where.line());
  }

  return !success;
}

#define CHECK(expr)                                                                                                                                                                                    \
  if (failed(expr)) {                                                                                                                                                                                  \
    return false;                                                                                                                                                                                      \
  }

struct Fixture {
  editor::AnimationTimeline view;
  Json record;
  int changes{};

  explicit Fixture(Json value)
  : record(std::move(value)) {
    view.setGeometry({.x = 0, .y = 0, .width = 920, .height = 310});
    view.setRecord(record);
    view.trackChanged.connect([this](const std::string& key, Json entries) {
      ++changes;
      record.update(Json{{key, std::move(entries)}});
      view.setRecord(record);
    });
  }

  bool click(glacier::Rect box) {
    using enum render::InputEventType;
    const auto point = rectCenter(box);
    CHECK(box.width > 0 && box.height > 0);
    CHECK(view.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}));
    CHECK(view.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}));
    return true;
  }

  bool drag(Vec2 from, Vec2 to, bool cancel = false) {
    using enum render::InputEventType;
    CHECK(view.handleEvent({.type = MouseDown, .x = from.x, .y = from.y, .button = 1}));
    const int before = changes;
    CHECK(view.handleEvent({.type = MouseMove, .x = to.x, .y = to.y, .leftButtonHeld = true}));
    CHECK(changes == before);
    if (cancel) {
      CHECK(view.handleEvent({.type = KeyEscape}));
    } else {
      CHECK(view.handleEvent({.type = MouseUp, .x = to.x, .y = to.y, .button = 1}));
    }

    return true;
  }
};

bool particles() {
  using enum render::InputEventType;
  Fixture test(Json::parse(R"({"effectName":"HitPhysical","soundTimings":[{"frame":2,"se":{"name":"Blow1"}},{"frame":2,"se":{"name":"Wind"}}],
                             "flashTimings":[{"frame":3,"duration":6,"extra":42},{"frame":5,"duration":2}]})",
                           nullptr, false));
  auto& view = test.view;
  view.setEffectLifetime({.kind = editor::EffectLifetime::Kind::Fixed, .minTicks = 16, .maxTicks = 16});
  CHECK(view.actions().rows().size() == 5);
  CHECK(view.actions().rows().front().kind == Kind::Effect && view.actions().rows().front().actions.empty());
  CHECK(view.actions().at(0, 0) == nullptr);
  view.setEffectLifetime({.kind = editor::EffectLifetime::Kind::Measured, .minTicks = 16, .maxTicks = 16, .frames = 21});
  CHECK(!view.isPlaying() && view.actions().rows().size() == 5);
  const auto* strip = view.actions().at(0, 20);
  CHECK(strip != nullptr && strip->kind == Kind::Effect && view.actions().at(0, 21) == nullptr);
  const auto sound = rectCenter(view.actionBounds(1, 2));
  const auto other = rectCenter(view.actionBounds(2, 2));
  CHECK(sound.y < other.y);
  CHECK(test.drag(sound, other));
  CHECK(test.changes == 1 && test.record.at("soundTimings").at(0).at("se").at("name") == "Wind");
  CHECK(view.actions().at(0, 20) != nullptr && view.actions().at(0, 21) == nullptr);
  const auto flash = view.actionBounds(3, 3);
  const float step = (flash.width + 2) / 6;
  const auto center = rectCenter(flash);
  const Vec2 grip{.x = flash.right() - 2, .y = center.y};
  CHECK(test.drag(grip, {.x = grip.x + (2 * step), .y = grip.y}, true));
  CHECK(test.changes == 1 && test.record.at("flashTimings").at(0).at("duration") == 6);
  CHECK(test.drag(grip, {.x = grip.x + (2 * step), .y = grip.y}));
  CHECK(test.changes == 2 && test.record.at("flashTimings").at(0).at("duration") == 8);
  CHECK(test.drag(center, {.x = center.x + step, .y = center.y}));
  const auto& entry = test.record.at("flashTimings").at(0);
  CHECK(test.changes == 3 && entry.at("frame") == 4 && entry.at("duration") == 8 && entry.at("extra") == 42);
  view.handleEvent({.type = MouseMove, .x = sound.x, .y = sound.y});
  CHECK(view.handleEvent({.type = MouseWheel, .y = 1, .control = true}));
  CHECK(view.actionBounds(1, 2).width > step - 2);
  view.setGeometry({.x = 0, .y = 0, .width = 540, .height = 136});
  CHECK(view.actionBounds(3, 4).width == 0);
  view.handleEvent({.type = MouseMove, .x = 220, .y = 90});
  CHECK(view.handleEvent({.type = MouseWheel, .y = -3}));
  CHECK(view.actionBounds(3, 4).width > 0);
  test.record.emplace("scale", 50);
  view.setRecord(test.record);
  CHECK(view.actions().at(0, 0) == nullptr);
  view.setEffectLifetime({.kind = editor::EffectLifetime::Kind::Measured, .minTicks = 16, .maxTicks = 16, .frames = 22});
  CHECK(view.actions().at(0, 21) != nullptr && view.actions().at(0, 22) == nullptr);

  return true;
}

bool cells() {
  Fixture test(Json::parse(R"({"frames":[[[-1],[12,20,30,100,0,false,255,1,42]],[],[[-1],[15]]],"timings":[]})", nullptr, false));
  auto const& view = test.view;
  CHECK(view.actions().rows().at(0).slot == 1);
  const auto start = rectCenter(view.actionBounds(0, 0));
  const auto occupied = rectCenter(view.actionBounds(0, 2));
  CHECK(test.drag(start, occupied));
  CHECK(test.changes == 0 && view.frame() == 0);
  CHECK(test.drag(start, {.x = (start.x + occupied.x) / 2, .y = occupied.y}));
  const auto& frames = test.record.at("frames");
  CHECK(test.changes == 1 && frames.at(0).at(1).at(0) == -1 && frames.at(1).at(1).at(8) == 42 && frames.at(2).at(1).at(0) == 15);

  return true;
}

bool placeCells() {
  Fixture test(Json::parse(R"({"frames":[[],[[2,4,6,57,23,true,125,0,42],[-1],null,[14,1,2]],[]],"timings":[{"frame":1,"flashScope":0}]})", nullptr, false));
  auto& view = test.view;
  view.setFrame(1);
  CHECK(view.placeCell(-1, 100, 3, 4) == -1);
  CHECK(!view.selectCell(1) && view.selectCell(0) && view.expanded(0));
  const auto original = test.record;
  view.setRecordWriter([&](const Json& snapshot, Json result) {
    if (snapshot != test.record) {
      return false;
    }

    test.record = std::move(result);
    ++test.changes;
    view.setRecord(test.record);
    return true;
  });

  CHECK(view.placeCell(-1, 100, 3, 4) == 1 && test.changes == 1);
  CHECK(view.frame() == 1 && view.expanded(0) && view.expanded(1));
  CHECK(test.record.at("frames").at(1).at(1) == Json::array({100, 3, 4, 100, 0, 0, 255, 1}));
  CHECK(view.placeCell(1, 100, 3, 4) == 1 && test.changes == 1);
  CHECK(view.placeCell(-1, 0, -408, 312) == 2);
  CHECK(view.placeCell(0, 199, 408, -312) == 0);
  CHECK(test.record.at("frames").at(1).at(0) == Json::array({199, 408, -312, 57, 23, true, 125, 0, 42}));
  CHECK(view.placeCell(3, 9, 5, 7) == 3);
  CHECK(test.record.at("frames").at(1).at(3) == Json::array({9, 5, 7}));
  CHECK(view.placeCell(15, 2, 0, 0) == 15);
  CHECK(test.record.at("frames").at(1).at(14) == Json::array({-1}));
  CHECK(view.placeCell(16, 2, 0, 0) == -1 && view.placeCell(-1, 200, 0, 0) == -1);
  CHECK(view.placeCell(-1, 2, 409, 0) == -1 && view.placeCell(-1, 2, 0, -313) == -1);
  CHECK(test.changes == 5 && test.record.at("timings") == original.at("timings"));
  CHECK(test.record.at("frames").at(0).empty() && test.record.at("frames").at(2).empty());
  for (int slot = 4; slot < 15; ++slot) {
    CHECK(view.placeCell(-1, 1, 1, 1) == slot);
  }

  CHECK(view.placeCell(-1, 2, 3, 4) == -1 && test.changes == 16);
  view.setFrame(2);
  CHECK(!view.selectCell(0));
  view.setRecordWriter([](const Json&, const Json&) {
    return false;
  });
  CHECK(view.placeCell(0, 1, 2, 3) == -1 && !view.selectCell(0));
  return true;
}

bool inlineKeys() {
  Fixture test(Json::parse(R"({"animation1Name":"Arrow","frames":[[[1,0,6,100,0,false,200,0]],[],[[8,30,10,200,30,true,100,1]]],
                               "timings":[{"frame":2,"se":{"name":"Target"}}]})",
                           nullptr, false));
  auto& view = test.view;
  auto* panel = dynamic_cast<editor::AnimationDetails*>(view.findChild("frameDetails"));
  auto const* insert = dynamic_cast<glacier::PushButton*>(view.findChild("insertFrame"));
  CHECK(panel != nullptr && insert != nullptr);
  const auto find = [&](std::string_view label) {
    for (int row = 0; row < panel->rowCount(); ++row) {
      if (panel->rowLabel(row) == label) {
        return row;
      }
    }

    return -1;
  };

  const auto step = view.frameWidth();
  const auto first = view.keyBounds(0, 0);
  const auto last = view.keyBounds(0, 2);
  CHECK(first.width > 0 && view.keyBounds(0, 1).width == 0);
  CHECK(last.x - first.x > step * 1.999F);
  CHECK(test.click(last));
  CHECK(view.frame() == 2 && !view.expanded(0) && view.frameWidth() == step);
  CHECK(test.click(view.disclosureBounds(0)));
  CHECK(view.expanded(0));
  CHECK(panel->cellText(find("X"), 1) == "30");
  CHECK(test.click(view.disclosureBounds(0)));
  CHECK(!view.expanded(0) && view.keyBounds(0, 2) == last);
  CHECK(test.click(view.disclosureBounds(0)));
  CHECK(view.expanded(0) && !view.expanded(1));
  view.setFrame(1);
  CHECK(panel->cellText(find("X"), 1) == "15" && panel->cellText(find("Scale"), 1) == "150%");
  CHECK(view.scrollToProperty(find("X")));
  const auto property = panel->fieldBounds(find("X"));
  CHECK(test.click(property));
  CHECK(!view.editingProperty() && view.frame() == 1);
  CHECK(!insert->isEnabled() && !view.insertFrame());
  const auto original = test.record;
  view.setRecordWriter([&](const Json& before, Json result) {
    CHECK(before == original);
    test.record = std::move(result);
    ++test.changes;
    return true;
  });

  CHECK(insert->isEnabled());
  CHECK(test.click(insert->geometry()));
  CHECK(test.changes == 1 && view.frame() == 2 && view.expanded(0));
  CHECK(test.record.at("frames").size() == 4 && test.record.at("frames").at(2).at(0).at(1) == 15);
  CHECK(test.record.at("frames").at(3) == original.at("frames").at(2) && test.record.at("timings").at(0).at("frame") == 3);
  CHECK(view.keyBounds(0, 2).width > 0 && view.keyBounds(0, 1).width == 0);

  return true;
}

bool livePanels() {
  Fixture test(Json::parse(R"({"animation1Name":"Light","frames":[[],[[1,0,6,100,0,false,200,0]],[],[[8,30]],[],[]],
                               "timings":[{"frame":2,"se":{"name":"Bell","volume":90,"pan":0,"pitch":100}}]})",
                           nullptr, false));
  auto& view = test.view;
  view.setGeometry({.x = 0, .y = 0, .width = 1080, .height = 460});
  view.setLooping(true);
  CHECK(test.click(view.disclosureBounds(0)));
  const auto second = view.disclosureBounds(1);
  const auto* panel = dynamic_cast<editor::AnimationDetails*>(view.findChild("frameDetails"));
  CHECK(panel != nullptr);
  const auto position = panel->fieldBounds(3);
  CHECK(position.width > 0 && position.height > 0);
  const auto start = std::chrono::steady_clock::now();
  int cancelled = 0;
  int played = 0;
  view.playbackCancelled.connect([&] {
    ++cancelled;
  });
  view.framesPlayed.connect([&](int first, int last) {
    played += last - first + 1;
  });
  view.setPlaying(true);
  for (int tick = 0; tick < 18; ++tick) {
    view.advance(start + std::chrono::milliseconds(((tick * 1000) + 14) / 15));
    CHECK(view.isPlaying() && view.frame() == tick % 6);
    CHECK(view.expanded(0) && view.disclosureBounds(1) == second);
    CHECK(panel->isVisible() && panel->rowCount() >= 10);
    CHECK(panel->rowLabel(2) == "Pattern" && panel->rowLabel(3) == "X" && panel->rowLabel(9) == "Blend");
    CHECK(panel->fieldBounds(3) == position && panel->fieldBounds(9).width > 0);
    const int frame = view.frame();
    if (frame <= 1) {
      CHECK(panel->cellText(3, 1) == "0" && panel->cellText(5, 1) == "100%");
    } else if (frame == 2) {
      CHECK(panel->cellText(3, 1) == "15");
    } else {
      CHECK(panel->cellText(3, 1) == "30" && panel->cellText(5, 1) == "—");
    }
    if (tick == 2 || tick == 11) {
      CHECK(test.click(view.disclosureBounds(1)));
    }

    CHECK(view.expanded(1) == (tick >= 2 && tick < 11));
    if (tick == 7) {
      CHECK(test.click(view.keyBounds(0, 3)));
      CHECK(view.expanded(0) && view.frame() == 1);
      CHECK(test.click(view.keyBounds(2, 2)));
      CHECK(!view.expanded(2) && view.frame() == 1);
    }

    CHECK(cancelled == 0 && played == tick + 1 && test.changes == 0);
  }

  return true;
}

bool interruptedInput() {
  using enum render::InputEventType;
  Fixture test(Json::parse(R"({"animation1Name":"Light","frames":[[],[[1]],[],[[8]],[],[]],"timings":[{"frame":2,"se":{"name":"Bell"}}]})", nullptr, false));
  auto& view = test.view;
  const auto* play = dynamic_cast<glacier::PushButton*>(view.findChild("playAnimation"));
  CHECK(play != nullptr);
  const auto pointer = [&](render::InputEventType type, Vec2 point, int button) {
    return view.handleEvent({.type = type, .x = point.x, .y = point.y, .button = button});
  };

  const auto disclosure = rectCenter(view.disclosureBounds(0));
  CHECK(pointer(MouseDown, disclosure, 1));
  pointer(MouseUp, disclosure, 3);
  CHECK(!view.expanded(0));
  CHECK(pointer(MouseUp, disclosure, 1) && view.expanded(0));

  const auto original = test.record;
  const auto key = rectCenter(view.keyBounds(2, 2));
  CHECK(pointer(MouseDown, key, 1));
  CHECK(view.handleEvent({.type = MouseMove, .x = key.x + view.frameWidth(), .y = key.y, .leftButtonHeld = true}));
  CHECK(view.frame() == 3);
  pointer(MouseUp, key, 3);
  CHECK(view.frame() == 3 && test.changes == 0);
  view.handleEvent({.type = MouseMove, .x = key.x + (2 * view.frameWidth()), .y = key.y, .leftButtonHeld = false});
  CHECK(view.frame() == 2 && test.changes == 0 && test.record == original);

  const auto button = rectCenter(play->geometry());
  CHECK(pointer(MouseDown, button, 1));
  pointer(MouseUp, button, 3);
  CHECK(!view.isPlaying());
  CHECK(pointer(MouseUp, button, 1) && view.isPlaying());
  CHECK(test.click(play->geometry()) && !view.isPlaying());
  CHECK(view.expanded(0) && test.changes == 0);

  const auto* toggle = dynamic_cast<glacier::PushButton*>(view.findChild("toggleFrameDetails"));
  CHECK(toggle != nullptr && test.click(toggle->geometry()));
  CHECK(view.expanded(0) && view.expanded(1) && view.expanded(2));
  CHECK(test.click(toggle->geometry()) && !view.detailsVisible());
  CHECK(test.changes == 0 && test.record == original);
  return true;
}

bool loopClock() {
  Fixture test(Json::parse(R"({"frames":[[],[],[],[],[],[],[],[],[],[],[],[],[],[],[],[],[],[],[],[]]})", nullptr, false));
  auto& view = test.view;
  view.setFrame(2);
  view.setLooping(true);
  view.setPlaying(true);
  const auto start = std::chrono::steady_clock::time_point{};
  for (int tick = 0; tick < 2400; ++tick) {
    const auto time = std::chrono::nanoseconds(((tick * 1000000000LL) + 59) / 60);
    view.advance(start + std::chrono::ceil<std::chrono::steady_clock::duration>(time));
    CHECK(view.frame() == (2 + (tick / 4)) % 20);
  }

  view.setLooping(false);
  view.advance(start + std::chrono::seconds(42));
  CHECK(view.frame() == 19 && !view.isPlaying());

  return true;
}

bool trackVisibility() {
  using enum render::InputEventType;
  Fixture test(Json::parse(R"({"id":1,"frames":[[[1],[2],[3]],[],[[8],[9],[10]]],
                                "timings":[{"frame":1,"se":{"name":"Bell"}}]})",
                           nullptr, false));
  auto& view = test.view;
  auto const* button = dynamic_cast<glacier::PushButton*>(view.findChild("trackVisibility"));
  auto const* menu = dynamic_cast<glacier::ScrollArea*>(view.findChild("trackList"));
  CHECK(button != nullptr && menu != nullptr && !menu->isVisible() && button->isEnabled());
  const auto start = std::chrono::steady_clock::now();
  const auto step = view.frameWidth();
  const auto top = view.keyBounds(0, 0);
  const auto data = test.record;
  CHECK(test.click(view.disclosureBounds(0)));
  view.setPlaying(true);
  view.advance(start);
  CHECK(test.click(button->geometry()));
  CHECK(menu->isVisible() && view.isPlaying());
  auto const* first = dynamic_cast<glacier::CheckBox*>(view.findChild("showTrack1"));
  auto const* all = dynamic_cast<glacier::CheckBox*>(view.findChild("showTrack0"));
  CHECK(first != nullptr && all != nullptr && all->isChecked() && first->isChecked());
  CHECK(test.click(first->geometry()));
  CHECK(!first->isChecked() && all->checkState() == glacier::CheckState::PartiallyChecked);
  CHECK(menu->isVisible() && !view.trackVisible(0) && view.expanded(0) && view.detailsVisible());
  CHECK(view.trackVisible(1) && view.keyBounds(1, 0).y > top.y);
  CHECK(view.keyBounds(0, 0) == top && view.actionBounds(0, 0).width > 0 && view.disclosureBounds(0).width > 0);
  CHECK(view.playback().hiddenCells.count() == 1 && view.playback().hiddenCells.test(0));
  view.advance(start + std::chrono::milliseconds(67));
  CHECK(view.isPlaying() && view.frame() == 1 && view.frameWidth() == step);
  CHECK(test.click(all->geometry()));
  CHECK(view.trackVisible(0) && view.detailsVisible() && view.expanded(0));
  CHECK(test.click(all->geometry()));
  CHECK(!view.trackVisible(0) && !view.trackVisible(1) && !view.trackVisible(2));
  CHECK(button->isEnabled() && view.detailsVisible() && !view.deleteKey());
  CHECK(view.playback().hiddenCells.count() == 3 && view.playback().mutedSounds.contains(0));
  CHECK(view.handleEvent({.type = KeyEscape}));
  CHECK(!menu->isVisible() && view.isPlaying());
  CHECK(test.click(view.eyeBounds(0)));
  CHECK(view.trackVisible(0) && !view.trackVisible(1) && view.expanded(0));
  CHECK(test.click(view.eyeBounds(0)));
  CHECK(!view.trackVisible(0) && view.expanded(0) && view.isPlaying());
  CHECK(test.click(button->geometry()));
  CHECK(view.handleEvent({.type = KeySpace}));
  CHECK(view.detailsVisible() && view.expanded(0) && view.trackVisible(2));
  CHECK(view.handleEvent({.type = KeyDown}));
  CHECK(view.handleEvent({.type = KeyEnter}));
  CHECK(!view.trackVisible(0) && view.trackVisible(1));
  CHECK(view.handleEvent({.type = KeyEscape}));
  view.advance(start + std::chrono::milliseconds(134));
  CHECK(view.frame() == 2 && view.isPlaying() && test.changes == 0 && test.record == data);
  view.setRecord(test.record);
  CHECK(!view.trackVisible(0));
  test.record.at("id") = 2;
  view.setRecord(test.record);
  CHECK(view.trackVisible(0) && !view.expanded(0));
  view.setGeometry({.x = 50, .y = 20, .width = 340, .height = 124});
  view.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  view.setGeometry(view.geometry());
  CHECK(button->geometry().x >= view.geometry().x && button->geometry().right() <= view.geometry().right());
  CHECK(test.click(button->geometry()));
  CHECK(menu->isVisible() && view.handleEvent({.type = KeyEnd}));
  CHECK(menu->scrollOffsetY() > 0 && view.handleEvent({.type = KeySpace}));
  CHECK(!view.trackVisible(static_cast<int>(view.actions().rows().size()) - 1));
  CHECK(view.handleEvent({.type = KeyHome}) && menu->scrollOffsetY() == 0);
  CHECK(view.handleEvent({.type = KeySpace}));
  CHECK(view.trackVisible(static_cast<int>(view.actions().rows().size()) - 1));

  return true;
}

bool combinedTiming() {
  Fixture test(Json::parse(R"({"frames":[[],[],[]],"timings":[{"frame":0,"se":{"name":"Tone"},"flashScope":1,"flashDuration":2,"flashColor":[255,128,64,255]}]})", nullptr, false));
  auto const& view = test.view;
  CHECK(view.actions().rows().size() == 3);
  const auto cue = view.keyBounds(1, 0);
  const auto flash = view.keyBounds(2, 0);
  CHECK(test.click(view.eyeBounds(1)));
  CHECK(view.playback().mutedSounds.contains(0) && view.playback().hiddenFlashes.empty());
  CHECK(test.click(view.eyeBounds(2)));
  CHECK(view.playback().mutedSounds.contains(0) && view.playback().hiddenFlashes.contains(0));
  CHECK(test.click(view.eyeBounds(1)));
  CHECK(view.playback().mutedSounds.empty() && view.playback().hiddenFlashes.contains(0));
  CHECK(view.keyBounds(1, 0) == cue && view.keyBounds(2, 0) == flash);
  CHECK(!view.expanded(1) && !view.expanded(2) && test.changes == 0);
  Fixture particles(Json::parse(R"({"effectName":"Hit","soundTimings":[],"flashTimings":[]})", nullptr, false));
  test.view.setAllTracksVisible(true);
  CHECK(view.playback() == editor::AnimationPlayback{});
  CHECK(particles.click(particles.view.eyeBounds(0)));
  CHECK(particles.view.playback().hideEffect);
  particles.view.setEffectLifetime({.kind = editor::EffectLifetime::Kind::Measured, .minTicks = 16, .maxTicks = 16, .frames = 22});
  CHECK(particles.view.playback().hideEffect && particles.view.keyBounds(0, 0).width > 0);

  return true;
}

bool firstAsset() {
  Fixture test(Json::parse(R"({"animation1Name":"","animation2Name":"Burst","frames":[[],[[4]],[[102]],[],[[-1]]]})", nullptr, false));
  auto& view = test.view;
  CHECK(!view.expanded(0) && view.actions().rows().front().label == "Burst");
  CHECK(test.click(view.disclosureBounds(0)));
  auto const* panel = dynamic_cast<editor::AnimationDetails*>(view.findChild("frameDetails"));
  CHECK(panel != nullptr && view.actions().rows().front().firstSheet == 1);
  for (int frame = 0; frame < 5; ++frame) {
    view.setFrame(frame);
    CHECK(view.actions().rows().front().label == "Burst");
    CHECK(panel->rowLabel(1) == "Sheet" && panel->cellText(1, 1) == (frame == 1 ? "None" : "Burst"));
  }

  test.record.at("animation1Name") = "Earlier";
  view.setRecord(test.record);
  view.setFrame(2);
  CHECK(view.actions().rows().front().firstSheet == 0 && view.actions().rows().front().label == "Earlier");
  CHECK(panel->cellText(1, 1) == "Burst");
  CHECK(test.click(view.disclosureBounds(0)));
  CHECK(!view.expanded(0) && view.actions().rows().front().label == "Earlier");
  test.record.at("animation1Name") = "";
  test.record.at("animation2Name") = "";
  view.setRecord(test.record);
  CHECK(view.actions().rows().front().label == "Cell 1");

  return true;
}
} // namespace

int main() {
  return particles() && cells() && placeCells() && inlineKeys() && livePanels() && interruptedInput() && loopClock() && trackVisibility() && combinedTiming() && firstAsset() ? EXIT_SUCCESS
                                                                                                                                                                              : EXIT_FAILURE;
}
