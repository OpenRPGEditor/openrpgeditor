#include "Editor/Database/AnimationActions.hpp"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <source_location>
#include <utility>
#include <vector>

namespace {
using Actions = editor::AnimationActions;
using Kind = Actions::Kind;
using Json = Actions::Json;

void check(bool result, std::source_location where = std::source_location::current()) {
  if (!result) {
    std::cerr << "Animation action check failed on line " << where.line() << '\n';
    std::exit(EXIT_FAILURE);
  }
}

template <typename T>
T require(std::optional<T> value, std::source_location where = std::source_location::current()) {
  if (value) {
    return std::move(*value);
  }

  std::cerr << "Missing animation result on line " << where.line() << '\n';
  std::exit(EXIT_FAILURE);
}

const Actions::Action& actionAt(const Actions& model, int row, int frame, std::source_location where = std::source_location::current()) {
  const auto* action = model.at(row, frame);
  check(action != nullptr, where);
  return *action;
}

void trackLabels() {
  auto record = Json::parse(R"({
    "animation1Name":"","animation2Name":"Burst",
    "frames":[[],[[-1],[5]],[],[[1],[108]],[[4],[9]]],"timings":[]
  })",
                            nullptr, false);
  Actions model;
  model.setRecord(record);
  const auto& rows = model.rows();
  check(rows.size() == 3);
  check(rows.front().label == "Cell 1" && rows.front().firstSheet == -1);
  check(rows.at(1).label == "Burst" && rows.at(1).firstSheet == 1);
  check(rows.at(1).actions.front().pattern == 5);

  record["animation1Name"] = "Flame";
  model.setRecord(record);
  check(rows.at(1).label == "Flame" && rows.at(1).firstSheet == 0);
  check(rows.at(1).actions.at(1).pattern == 108);
}

void resourceRuns() {
  auto record = Json::parse(R"({
    "animation1Name":"Burst","animation2Name":"Aura",
    "frames":[[[1,4,3]],[[4,17,2]],[[99,3,8]],[[100]],[[101]],[],[[100]]],
    "timings":[{"frame":0,"se":{"name":"Wind","volume":20}},{"frame":1,"se":{"name":"Wind","volume":95}},
               {"frame":2,"se":{"name":"Wave"}},{"frame":4,"se":{"name":"Wave"}}]
  })",
                            nullptr, false);
  const auto before = record.dump();
  Actions model;
  model.setRecord(record);
  using Runs = std::vector<Actions::Interval>;
  check(model.rows().size() == 3);
  check(model.rows().at(0).resourceRuns == Runs({{.first = 0, .end = 3}, {.first = 3, .end = 5}}));
  check(model.rows().at(2).resourceRuns == Runs({{.first = 0, .end = 2}}));
  check(actionAt(model, 0, 1).pattern == 4 && actionAt(model, 0, 2).pattern == 99);
  check(actionAt(model, 2, 0).index == 0 && actionAt(model, 2, 1).index == 1);
  check(model.at(0, 5) == nullptr && actionAt(model, 0, 6).pattern == 100);
  check(record.dump() == before);

  record["animation2Name"] = "Burst";
  model.setRecord(record);
  check(model.rows().at(0).resourceRuns == Runs({{.first = 0, .end = 5}}));
  record.erase("animation1Name");
  record.erase("animation2Name");
  model.setRecord(record);
  check(model.rows().at(0).resourceRuns.empty());
}

void sampleSparseCells() {
  const auto record = Json::parse(R"({
    "frames":[[[-1],[9,0,10,120,0,false,200,1,"kept"]],[],[[-1],[13,30,20,100,90,true,100,2]]],
    "timings":[{"frame":0,"se":{"name":"A","volume":100}},{"frame":2,"se":{"name":"B","volume":50}},null]
  })",
                                  nullptr, false);
  Actions model;
  model.setRecord(record);
  check(model.extent() == 3 && model.rows().front().slot == 1);
  const std::vector<Actions::Interval> bounds{{.first = 0, .end = 1}, {.first = 2, .end = 3}};
  check(model.rows().front().intervals == bounds);
  const auto cell = require(model.sample(record, 0, 1));
  check(!cell.keyed && model.at(0, 1) == nullptr);
  check(cell.value == Json::array({9, 15, 15, 110, 45, false, 150, 1, "kept"}));
  const auto sound = require(model.sample(record, 2, 1));
  check(sound.value["se"]["volume"] == 75 && sound.value["se"]["name"] == "A");
  const auto duplicate = require(model.insert(record, 0, 1));
  check(duplicate.frame == 2 && duplicate.record["frames"][2][1] == cell.value);
  check(duplicate.record["frames"][2][0] == Json::array({-1}));
  check(duplicate.record["timings"][0]["frame"] == 0 && duplicate.record["timings"][1]["frame"] == 3);
  check(duplicate.record["timings"][2].is_null() && record["frames"].size() == 3);
  const auto keyed = require(model.insert(record, 2, 1));
  check(keyed.record["timings"].back()["se"]["volume"] == 75 && keyed.record["timings"].back()["frame"] == 1);
  check(!model.sample(record, -1, 0) && !model.sample(record, 0, -1));
  check(!model.insert(record, -1, 3) && !model.insert(record, 650, 0));
}

void flashTicks() {
  check(Actions::flashOpacity(0, 1, true) == .75F);
  check(Actions::flashOpacity(0, 1, false) == 0.F);
  check(Actions::flashOpacity(1, 4, false) == .5F);
  check(Actions::flashOpacity(2, 4, true) == .4375F);
  check(Actions::flashOpacity(1, 0, false) == 0.F);
  const auto record = Json::parse(R"({"flashTimings":[{"frame":3,"duration":4,"color":[255,0,0,200]}]})", nullptr, false);
  Actions model;
  model.setRecord(record);
  check(model.extent() == 7 && !model.sample(record, 1, 2));
  const auto flash = require(model.sample(record, 1, 4));
  check(flash.value["color"][3] == 100);
  const auto changed = require(model.insert(record, 1, 4));
  check(changed.record["flashTimings"][1]["frame"] == 4 && changed.record["flashTimings"][1]["color"][3] == 100);
  check(record["flashTimings"][0]["color"][3] == 200);
}

void emptyRecords() {
  Actions model;
  model.setRecord(Json::object(), 100);
  check(model.rows().size() == 2);
  check(model.rows().at(0).kind == Kind::Sound && model.rows().at(1).kind == Kind::Flash);
  check(model.at(0, 0) == nullptr && model.at(1, 0) == nullptr);

  model.setRecord(Json{{"effectName", "Burst"}});
  check(model.rows().size() == 2);

  const Json sparse = {{"frames", nullptr}, {"effectName", "Burst"}, {"soundTimings", Json::array({{{"frame", 0}}})}};
  model.setRecord(sparse, 9);
  check(model.rows().size() == 1 && model.rows().at(0).kind == Kind::Timing && model.at(0, 0) == nullptr);

  model.setRecord(nullptr);
  check(model.rows().empty() && model.at(-1, 0) == nullptr && model.at(0, 0) == nullptr);
}

void mzActions() {
  const auto record = Json::parse(R"({
    "effectName":"Burst","speed":200,"offsetY":4,
    "soundTimings":[
      {"frame":6,"se":{"name":"Late"},"plugin":5},
      {"frame":2,"se":{"name":"First","volume":77}},
      null,{"frame":2,"se":{"name":"Second"}},{"frame":4,"se":{"name":"Third"}},
      false,{"frame":18446744073709551615},{"frame":0,"se":{"name":""}},{"frame":-1},{}
    ],
    "flashTimings":[
      {"frame":4,"duration":3,"color":[1,2,3,4,5],"extra":true},
      {"frame":1,"duration":3},{"frame":2,"duration":4},{"frame":2,"duration":2},
      null,{"frame":4,"duration":1},{"frame":6,"color":[1,2,3,4]}
    ]
  })",
                                  nullptr, false);
  check(!record.is_discarded());
  const auto before = record.dump();
  Actions model;
  model.setRecord(record, 17);
  const auto& rows = model.rows();
  check(rows.size() == 6 && rows.at(0).kind == Kind::Effect);
  const auto* effect = model.at(0, 16);
  check(effect != nullptr && effect->frame == 0 && effect->length == 17 && effect->label == "Burst");
  check(model.at(0, 17) == nullptr && model.at(0, -1) == nullptr && model.at(6, 0) == nullptr);
  check(!Actions::move(record, *effect, 3) && !Actions::resize(record, *effect, 7));

  check(rows.at(1).kind == Kind::Sound && rows.at(1).actions.size() == 4 && rows.at(2).actions.size() == 1);
  const auto* first = model.at(1, 2);
  const auto* second = model.at(2, 2);
  const auto* third = model.at(1, 4);
  check(first != nullptr && first->index == 1 && first->label == "First");
  check(second != nullptr && second->index == 3 && second->label == "Second");
  check(third != nullptr && third->index == 4 && model.at(2, 3) == nullptr);
  check(actionAt(model, 1, 0).index == 7 && model.at(1, 1) == nullptr);

  // Two simultaneous starts overlap an earlier flash. When two rows
  // become free, the next equal starts reuse the lower row first.
  check(rows.at(3).kind == Kind::Flash && rows.at(4).kind == Kind::Flash && rows.at(5).kind == Kind::Flash);
  check(actionAt(model, 3, 2).index == 1);
  check(actionAt(model, 4, 2).index == 2);
  check(actionAt(model, 5, 2).index == 3);
  check(actionAt(model, 5, 4).index == 5 && model.at(5, 5) == nullptr);
  const auto* flash = model.at(3, 4);
  check(flash != nullptr && flash->index == 0 && flash->length == 3 && model.at(3, 6) == flash && model.at(3, 7) == nullptr);
  const auto* marker = model.at(4, 6);
  check(marker != nullptr && marker->length == 1 && !Actions::resize(record, *marker, 7));

  auto expected = record["flashTimings"];
  expected[0]["duration"] = 999;
  const auto resized = require(Actions::resize(record, *flash, 999));
  check(resized.key == "flashTimings" && resized.entries.dump() == expected.dump());
  check(!Actions::resize(record, *flash, 1000) && !Actions::resize(record, *flash, 0) && !Actions::resize(record, *first, 2));

  expected = record["soundTimings"];
  expected[3]["frame"] = 6;
  const auto moved = require(Actions::move(record, *second, 6));
  check(moved.key == "soundTimings" && moved.index == 3 && moved.entries.dump() == expected.dump());
  check(!Actions::move(record, *second, 2) && !Actions::move(record, *second, -1));
  auto changed = record;
  changed[moved.key] = moved.entries;
  check(!Actions::move(changed, *second, 7));

  const auto ordered = require(Actions::reorder(record, *third, 1));
  check(ordered.index == 1 && ordered.key == "soundTimings");
  const auto& sounds = record["soundTimings"];
  check(ordered.entries[1] == sounds[4] && ordered.entries[3] == sounds[1] && ordered.entries[4] == sounds[3]);
  check(ordered.entries[2].is_null() && !Actions::reorder(record, *third, 2) && !Actions::reorder(record, *third, 6));
  check(!Actions::reorder(record, *flash, 1) && !Actions::reorder(record, *first, 10));
  changed[ordered.key] = ordered.entries;
  model.setRecord(changed, 17);
  const auto* shifted = model.at(1, 4);
  check(shifted != nullptr && shifted->index == 1);
  const auto restored = require(Actions::reorder(changed, *shifted, 4));
  check(restored.entries.dump() == sounds.dump());
  check(record.dump() == before);
}

void mvCells() {
  const auto record = Json::parse(R"({
    "frames":[
      [[-1,11],null,[104,7,8,100,0,false,255,0,{"private":1}],[],[0]],
      [null],[[],[],[-1,"hidden"],[99]],[null,null,[33]],null,[[1],[],false],[[],[],null]
    ],
    "animation1Name":"First","animation2Name":"Second","animation2Hue":42,
    "timings":[],"position":2
  })",
                                  nullptr, false);
  check(!record.is_discarded());
  const auto before = record.dump();
  Actions model;
  model.setRecord(record, 3);
  const auto& rows = model.rows();
  check(rows.size() == 5 && rows.at(4).kind == Kind::Timing);
  check(rows.at(0).slot == 0 && rows.at(1).slot == 2 && rows.at(2).slot == 3 && rows.at(3).slot == 4);
  check(rows.at(0).label == "First" && rows.at(1).label == "Second" && rows.at(2).label == "First" && rows.at(3).label == "First");
  check(model.at(0, 0) == nullptr && model.at(1, 2) == nullptr && model.at(0, 4) == nullptr);
  const auto* cell = model.at(1, 0);
  check(cell != nullptr && cell->slot == 2 && cell->index == 0 && cell->pattern == 104 && cell->label == "Pattern 105");
  const auto source = require(Actions::source(record, *cell));
  check(source.name == "Second" && source.hue == 42 && source.x == 768 && source.y == 0 && Actions::CellSource::SIZE == 192);
  const auto first = require(Actions::source(record, actionAt(model, 2, 2)));
  check(first.name == "First" && first.x == 768 && first.y == 3648 && first.hue == 0);
  auto incomplete = record;
  incomplete.erase("animation2Name");
  check(!Actions::source(incomplete, *cell) && !incomplete.contains("animation2Name"));

  const auto& frames = record["frames"];
  const auto moved = require(Actions::move(record, *cell, 1));
  check(moved.key == "frames" && moved.index == 1);
  auto expected = frames;
  expected[1].push_back(Json::array({-1}));
  expected[1].push_back(frames[0][2]);
  expected[0][2] = Json::array({-1});
  check(moved.entries.dump() == expected.dump());

  const auto hidden = require(Actions::move(record, *cell, 2));
  check(hidden.entries[0][2] == frames[2][2] && hidden.entries[2][2] == frames[0][2]);
  const auto empty = require(Actions::move(record, *cell, 6));
  check(empty.entries[6][2] == frames[0][2] && empty.entries[6][0].empty());
  for (const int target : {-1, 0, 3, 4, 5, 7}) {
    check(!Actions::move(record, *cell, target));
  }

  incomplete["frames"] = moved.entries;
  check(!Actions::move(incomplete, *cell, 2) && !Actions::source(incomplete, *cell));
  check(record.dump() == before);
}

void mvTimings() {
  const auto record = Json::parse(R"({
    "frames":[[],[],[],[]],
    "timings":[
      {"frame":0,"se":{"name":"Bell","pan":7},"flashScope":2,"flashDuration":3,"unknown":1},
      null,{"frame":0,"se":null,"flashScope":3,"flashDuration":2},
      {"frame":0,"se":{"name":""},"flashScope":0,"flashDuration":22},
      {"frame":0,"se":{"name":"Boom"}},{"frame":1},{"frame":0,"flashScope":0}
    ]
  })",
                                  nullptr, false);
  check(!record.is_discarded());
  const auto before = record.dump();
  Actions model;
  model.setRecord(record);
  const auto& rows = model.rows();
  check(rows.size() == 6 && rows.at(0).kind == Kind::Timing && rows.at(1).kind == Kind::Timing);
  check(actionAt(model, 0, 0).index == 3 && actionAt(model, 1, 0).index == 6);
  check(actionAt(model, 0, 1).index == 5);
  const auto* bell = model.at(2, 0);
  const auto* flash = model.at(4, 1);
  check(bell != nullptr && flash != nullptr && bell->kind == Kind::Sound && flash->kind == Kind::Flash);
  check(bell->index == 0 && flash->index == 0 && model.at(4, 3) == nullptr);
  check(actionAt(model, 3, 0).index == 4 && actionAt(model, 5, 0).index == 2);

  const auto fromSound = require(Actions::move(record, *bell, 2));
  const auto fromFlash = require(Actions::move(record, *flash, 2));
  auto expected = record["timings"];
  expected[0]["frame"] = 2;
  check(fromSound.key == "timings" && fromFlash.key == "timings");
  check(fromSound.entries.dump() == expected.dump() && fromFlash.entries.dump() == expected.dump());
  check(!Actions::move(record, *bell, 4));

  expected = record["timings"];
  expected[0]["flashDuration"] = 200;
  const auto resized = require(Actions::resize(record, *flash, 200));
  check(resized.entries.dump() == expected.dump() && !Actions::resize(record, *flash, 201));
  const auto ordered = require(Actions::reorder(record, *bell, 4));
  expected = record["timings"];
  expected[0].swap(expected[4]);
  check(ordered.entries.dump() == expected.dump() && !Actions::reorder(record, *bell, 2));
  check(record.dump() == before);
}

void timingEdits() {
  const Json empty = {{"frames", Json::array()}};
  check(!Actions::addTiming(empty, Kind::Timing, 0));
  const Json cells = {{"frames", Json::array({Json::array(), Json::array()})}};
  check(!Actions::addTiming(cells, Kind::Flash, 0));
  check(!Actions::addTiming(cells, Kind::Timing, 2));
  const auto timing = require(Actions::addTiming(cells, Kind::Timing, 1));
  check(timing.key == "timings" && timing.index == 0 && timing.entries.front().at("frame") == 1);
  const Json effect = {{"effectName", "Hit"}};
  check(!Actions::addTiming(effect, Kind::Timing, 0));
  check(!Actions::addTiming(effect, Kind::Sound, -1));
  check(!Actions::addTiming(effect, Kind::Flash, 999));
  const auto sound = require(Actions::addTiming(effect, Kind::Sound, 998));
  check(sound.key == "soundTimings" && sound.entries.front().at("se").at("pitch") == 100);
  const auto flash = require(Actions::addTiming(effect, Kind::Flash, 0));
  check(flash.key == "flashTimings" && !flash.entries.front().contains("se"));
  const Json mixed = Json::parse(R"({"frames":[[],[]],"timings":[{"frame":0,"custom":7},{"frame":0,"custom":8}]})", nullptr, false);
  check(!Actions::moveTiming(mixed, Kind::Timing, 0, 2));
  const auto moved = require(Actions::moveTiming(mixed, Kind::Timing, 1, 1));
  check(moved.entries.front() == mixed.at("timings").front() && moved.entries.back().at("custom") == 8 && moved.entries.back().at("frame") == 1);
  check(!Actions::removeTiming(mixed, Kind::Flash, 0) && !Actions::removeTiming(mixed, Kind::Timing, 2));
  const auto removed = require(Actions::removeTiming(mixed, Kind::Timing, 0));
  check(removed.entries.size() == 1 && removed.entries.front() == mixed.at("timings").back());
}
} // namespace

int main() {
  timingEdits();
  emptyRecords();
  mzActions();
  mvCells();
  mvTimings();
  sampleSparseCells();
  resourceRuns();
  trackLabels();
  flashTicks();
}
