#include "Editor/Database/CommonEventPlayback.hpp"

#include <cstdlib>
#include <iostream>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <source_location>
#include <utility>

namespace {
using Json = nlohmann::ordered_json;
using editor::CommonEventPlayback;

void require(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::cerr << "Common event playback test failed at " << line.line() << "\n";
    std::quick_exit(EXIT_FAILURE);
  }
}

Json command(int code, Json args = Json::array(), int depth = 0) {
  return {{"code", code}, {"parameters", std::move(args)}, {"indent", depth}};
}

void checkPlayback() {
  CommonEventPlayback playback;
  auto page = Json::array({
      command(231, {1, "Folder/Day"}),
      command(230, {2}),
      command(355, {R"js($gameScreen.showPicture(2, "Folder/Night", 0, $gameVariables.value(3), 0, 100, 100, 255, 0);)js"}),
      command(235, {1}),
      command(655, {" $gameScreen.erasePicture(2); "}),
      command(655, {"$gameScreen.showPicture(3, 'Stars', 0, 0, 0)"}),
      command(235, {3}),
      command(0),
  });
  const auto before = page;
  require(playback.load(page) && page == before && playback.current() == -1 && playback.skipped() == 0);
  page.clear();
  const auto& frames = playback.frames();
  require(frames.size() == 3 && frames.at(0).name == "Folder/Day" && frames.at(1).name == "Folder/Night" && frames.at(2).name == "Stars");
  require(frames.at(1).pictureId == 2 && frames.at(1).row == 2 && !playback.seek(-1) && !playback.seek(3));

  for (int tick = 0; tick < 4; ++tick) {
    playback.tick();
    require(playback.current() == 0);
  }

  playback.tick();
  require(playback.current() == 1);
  playback.tick();
  require(playback.current() == 1);
  playback.tick();
  require(playback.current() == -1);
  playback.tick();
  require(playback.current() == 2);
  playback.tick();
  require(playback.current() == -1);
  playback.tick();
  playback.tick();
  require(playback.current() == 0);
  playback.tick();
  require(playback.seek(2) && playback.current() == 2);
  playback.tick();
  require(playback.current() == -1);
}

void checkBranches() {
  const auto page = Json::array({
      command(111, {0, 9, 0}),
      command(111, {1, 2, 1, 3, 3}, 1),
      command(231, {1, "Greater"}, 2),
      command(411, {}, 1),
      command(231, {1, "Lower"}, 2),
      command(412, {}, 1),
      command(411),
      command(231, {1, "Off"}, 1),
      command(412),
      command(0),
  });
  CommonEventPlayback playback;
  require(playback.load(page));
  require(playback.switches().size() == 1 && !playback.switches().at(9));
  require(playback.variables().size() == 2 && playback.variables().at(2) == 0 && playback.variables().at(3) == 0);
  const auto expect = [&](int key) {
    playback.reset();
    require(playback.current() == -1);
    for (int tick = 0; tick < 20; ++tick) {
      playback.tick();
      if (tick >= 2) {
        require(playback.current() == key);
      }
    }
  };
  expect(2);
  playback.setSwitch(9, true);
  expect(1);
  playback.setVariable(2, 10);
  expect(0);
  playback.setVariable(3, 10);
  expect(1);
  playback.setSwitch(99, true);
  playback.setVariable(99, 25);
  require(playback.switches().size() == 1 && playback.variables().size() == 2);

  for (int comparison = 0; comparison < 6; ++comparison) {
    auto test = page;
    test.at(0).at("parameters").at(2) = 1;
    test.at(1).at("parameters") = Json::array({1, 4, 0, -5, comparison});
    require(playback.load(test) && playback.variables().size() == 1);
    playback.setVariable(4, -4);
    expect(comparison == 1 || comparison == 3 || comparison == 5 ? 0 : 1);
    playback.setVariable(4, -5);
    expect(comparison <= 2 ? 0 : 1);
  }
}

void checkUnsupported() {
  const auto page = Json::array({
      command(355, {"console.log('not a picture')"}),
      command(355, {"$gameScreen.showPicture(2, 'Folder/' + name, 0)"}),
      command(355, {"$gameScreen.showPicture(2, '../Other', 0)"}),
      command(355, {"$gameScreen.showPicture()"}),
      command(231, {3, "D:/file"}),
      command(231, {3, ""}),
      command(230, {false}),
      command(111, {12, "script()"}),
      command(231, {1, "Manual"}, 1),
      command(411),
      command(231, {2, "Other"}, 1),
      command(412),
      command(0),
  });
  CommonEventPlayback playback;
  require(playback.load(page) && playback.frames().size() == 2 && playback.skipped() == 8);
  for (int tick = 0; tick < 30; ++tick) {
    playback.tick();
    require(playback.current() == -1);
  }

  require(playback.seek(0) && playback.current() == 0);
  require(!playback.load(Json::array({command(111, {0, 1, 0})})) && playback.current() == -1 && playback.frames().empty());
  require(!playback.load(Json::array({command(411), command(412)})));
  require(!playback.load(Json::array({command(111, {0, 1, 1}), command(411), command(411), command(412)})));
  require(!playback.load(Json::array({nullptr})));
  require(!playback.load(Json::object()));
  require(playback.load(Json::array()) && playback.frames().empty());
  playback.tick();
  require(playback.current() == -1);
}
} // namespace

int main() {
  checkPlayback();
  checkBranches();
  checkUnsupported();
}
