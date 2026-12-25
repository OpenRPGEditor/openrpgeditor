#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include <cstdio>
#include <fstream>

#define CHECK(expr)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(expr)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "Line %d failed %s\n", __LINE__, #expr);                                                                                                                                    \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

namespace {
namespace fs = std::filesystem;

struct TestProject {
  fs::path root;

  ~TestProject() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

int editorIntegration() {
  using enum glacier::render::InputEventType;
  using Json = nlohmann::ordered_json;
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec);
  CHECK(!ec);
  const auto dir = temp / std::format("ore-animation-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(fs::create_directory(dir, ec));
  TestProject fixture{dir};
  const auto data = dir / "data";
  CHECK(fs::create_directory(data, ec));
  std::ofstream(dir / "Game.rmmzproject") << "RPGMZ 1.0.0";
  const auto file = data / "Animations.json";
  const auto original =
      Json::parse(R"([null,{"id":1,"name":"Spark","soundTimings":[{"frame":0,"custom":42}],"flashTimings":[]},{"id":2,"name":"Legacy","frames":[[],[],[],[]],"timings":[]}])", nullptr, false);
  std::ofstream(file) << original;
  std::ofstream(data / "Classes.json") << R"([null,{"id":1,"name":"Mage"}])";
  editor::DatabasePageEditor view;
  view.setGeometry({10, 20, 850, 520});
  auto& pages = view.pages();
  pages.setDirectory(data);
  view.open(9);
  auto* timeline = dynamic_cast<editor::AnimationTimeline*>(view.findChild("animationTimeline"));
  auto* value = dynamic_cast<glacier::LineEdit*>(view.findChild("value"));
  auto* records = dynamic_cast<glacier::TableView*>(view.findChild("records"));
  auto* fields = dynamic_cast<glacier::TreeView*>(view.findChild("fields"));
  CHECK(timeline && timeline->isVisible() && value && records && fields);
  const auto g = timeline->geometry();
  CHECK(records->geometry().bottom() < g.y && fields->geometry().bottom() < g.y && g.bottom() <= view.geometry().bottom());
  auto send = [&](glacier::render::InputEventType type, int frame, int clicks = 1) {
    glacier::Vec2 p{g.x + 124.5f + 13 * frame, g.y + 78};
    return view.handle({.type = type, .x = p.x, .y = p.y, .button = 1, .clicks = clicks, .leftButtonHeld = type != MouseUp}, p);
  };

  CHECK(send(MouseDown, 0));
  CHECK(fields->rowLabel(fields->selectedRow()) == "Frame" && value->text() == "0");
  CHECK(send(MouseMove, 5) && !pages.currentModified());
  CHECK(send(MouseUp, 5) && pages.currentModified() && value->text() == "5");
  CHECK(pages.document()[1]["soundTimings"][0]["custom"] == 42);
  CHECK(pages.undo() && !pages.currentModified());
  view.refresh();
  CHECK(value->text() == "0" && pages.undo(true));
  view.refresh();
  CHECK(value->text() == "5");
  CHECK(send(MouseDown, 6, 2));
  CHECK(pages.document()[1]["soundTimings"].size() == 2);
  CHECK(view.handle({.type = KeyDelete}, {}));
  CHECK(pages.document()[1]["soundTimings"].size() == 1);
  auto row = glacier::util::rectCenter(records->rowRect(1));
  CHECK(view.handle({.type = MouseDown, .x = row.x, .y = row.y, .button = 1}, row));
  CHECK(timeline->frame() == 0 && !timeline->addKey(1));
  CHECK(send(MouseDown, 2, 2));
  CHECK(pages.document()[2]["timings"][0]["frame"] == 2 && pages.save());
  CHECK(!pages.currentModified() && Json::parse(std::ifstream(file), nullptr, false) == pages.document());
  timeline->setPlaying(true);
  view.filter("unmatched", true);
  CHECK(!timeline->isVisible() && !timeline->isPlaying());
  view.filter("", true);
  CHECK(timeline->isVisible());
  view.open(1);
  CHECK(!timeline->isVisible() && records->geometry().bottom() > g.y);
  const auto system = data / "System.json";
  std::ofstream(system) << R"({"title1Name":"Sky","title2Name":"Frame","battleback1Name":"Grass","battleback2Name":"Forest","gameTitle":"Test","custom":42})";
  view.open(12);
  auto* advanced = dynamic_cast<glacier::CheckBox*>(view.findChild("advanced"));
  CHECK(advanced && advanced->isVisible() && !advanced->isChecked() && !fields->isVisible());
  advanced->click();
  CHECK(fields->isVisible());
  auto* images = dynamic_cast<glacier::PushButton*>(view.findChild("add"));
  CHECK(images && !images->isEnabled());
  std::vector<std::string> request;
  view.imagePairRequested.connect([&](auto directory1, auto directory2, auto first, auto second) {
    request = {directory1, directory2, first, second};
  });

  auto choose = [&](std::string_view label) {
    request.clear();
    for (int row = 0; row < fields->rowCount(); ++row) {
      if (fields->rowLabel(row) != label) {
        continue;
      }

      fields->setSelectedRow(row);
      const auto pos = glacier::util::rectCenter(images->geometry());
      return view.handle({.type = MouseDown, .x = pos.x, .y = pos.y, .button = 1}, pos);
    }

    return false;
  };

  CHECK(choose("Title2 Name"));
  CHECK(request == std::vector<std::string>({"titles1", "titles2", "Sky", "Frame"}));
  CHECK(!pages.isModified());
  view.setImagePair("Night", "");
  CHECK(pages.currentModified() && pages.document()["title1Name"] == "Night" && pages.document()["title2Name"] == "");
  CHECK(pages.undo() && !pages.currentModified() && pages.document()["title1Name"] == "Sky" && pages.document()["title2Name"] == "Frame");
  CHECK(pages.undo(true));
  view.refresh();
  CHECK(choose("Title1 Name") && request == std::vector<std::string>({"titles1", "titles2", "Night", ""}));
  CHECK(choose("Battleback1 Name"));
  CHECK(request == std::vector<std::string>({"battlebacks1", "battlebacks2", "Grass", "Forest"}));
  view.setImagePair("Sand", "Ruins");
  CHECK(choose("Battleback2 Name") && request == std::vector<std::string>({"battlebacks1", "battlebacks2", "Sand", "Ruins"}));
  CHECK(pages.document()["title1Name"] == "Night" && pages.document()["custom"] == 42);
  CHECK(pages.save() && Json::parse(std::ifstream(system), nullptr, false) == pages.document());
  view.open(1);
  view.setImagePair("Unexpected", "Change");
  CHECK(!pages.isModified() && !images->isEnabled());
  return 0;
}
} // namespace

int main(int argc, char** argv) {
  CHECK(editorIntegration() == 0);
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  editor::AnimationTimeline timeline;
  timeline.setGeometry({0, 0, 600, 144});
  Json record = {{"id", 4}, {"soundTimings", Json::array({Json{{"frame", 0}, {"custom", "retained"}, {"se", {{"name", "Wind"}}}}})}, {"flashTimings", Json::array()}};
  int edits = 0;
  timeline.trackChanged.connect([&](std::string key, Json data) {
    ++edits;
    record[key] = std::move(data);
    timeline.setRecord(record);
  });

  timeline.setRecord(record);
  auto mouse = [&](glacier::render::InputEventType type, int frame, float y, int clicks = 1) {
    return timeline.handleEvent({.type = type, .x = 124.5f + 13 * frame, .y = y, .button = 1, .clicks = clicks});
  };

  CHECK(mouse(MouseDown, 0, 80));
  CHECK(mouse(MouseMove, 3, 80));
  CHECK(timeline.frame() == 3 && edits == 0);
  CHECK(mouse(MouseUp, 4, 80));
  CHECK(edits == 1 && record["soundTimings"][0]["frame"] == 4);
  CHECK(record["soundTimings"][0]["custom"] == "retained");
  CHECK(record["soundTimings"][0]["se"]["name"] == "Wind");
  CHECK(mouse(MouseDown, 4, 80));
  CHECK(mouse(MouseMove, 6, 80));
  CHECK(timeline.handleEvent({.type = KeyEscape}));
  CHECK(timeline.frame() == 4 && edits == 1);
  CHECK(mouse(MouseDown, 6, 48));
  CHECK(mouse(MouseUp, 8, 48));
  CHECK(timeline.frame() == 8 && edits == 1);
  CHECK(mouse(MouseDown, 8, 120, 2));
  CHECK(record["flashTimings"][0]["duration"] == 30);
  CHECK(timeline.addKey(1));
  CHECK(record["flashTimings"].size() == 2);
  CHECK(mouse(MouseDown, 8, 120));
  CHECK(mouse(MouseUp, 9, 120));
  CHECK(record["flashTimings"][0]["frame"] == 9);
  CHECK(record["flashTimings"][1]["frame"] == 8);
  CHECK(timeline.handleEvent({.type = KeyDelete}));
  CHECK(record["flashTimings"].size() == 1);
  CHECK(timeline.handleEvent({.type = KeyEnd}));
  CHECK(timeline.frame() == 998);
  timeline.setPlaying(true);
  const auto start = std::chrono::steady_clock::now();
  timeline.advance(start);
  timeline.advance(start + std::chrono::milliseconds(100));
  CHECK(timeline.frame() == 6);
  timeline.setPlaying(false);
  timeline.advance(start + std::chrono::seconds(1));
  CHECK(timeline.frame() == 6);
  record = {{"id", 2}, {"frames", Json::array({1, 2, 3, 4, 5})}, {"timings", Json::array()}};
  timeline.setRecord(record);
  CHECK(timeline.frame() == 0);
  CHECK(timeline.addKey(0));
  CHECK(!timeline.addKey(1));
  CHECK(record["timings"][0]["flashScope"] == 0);
  CHECK(record["timings"][0]["se"]["volume"] == 90);
  timeline.setPlaying(true);
  timeline.advance(start);
  timeline.advance(start + std::chrono::milliseconds(140));
  CHECK(timeline.frame() == 2);
  timeline.advance(start + std::chrono::seconds(1));
  CHECK(!timeline.isPlaying() && timeline.frame() == 4);
  record["timings"] = "invalid";
  timeline.setRecord(record);
  CHECK(!timeline.addKey(0));
  CHECK(!timeline.deleteKey());
  CHECK(record["timings"] == "invalid");
  for (int i = 1; i < argc; ++i) {
    std::ifstream file(argv[i]);
    auto animations = Json::parse(file, nullptr, false);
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
