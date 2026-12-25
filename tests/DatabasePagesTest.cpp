#include "Editor/Database/DatabasePages.hpp"

#include <chrono>
#include <fstream>
#include <limits>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

struct Fixture {
  fs::path path;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

Json read(const fs::path& file) {
  return Json::parse(std::ifstream(file), nullptr, false);
}
} // namespace

int main(int argc, char** argv) {
  editor::DatabasePages pages;
  if (argc > 1) {
    pages.setDirectory(argv[1]);
    for (int category : {1, 2, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14}) {
      if (!pages.select(category)) {
        return 100 + category;
      }

      if (pages.document().is_array() && pages.document().size() > 1 && pages.document()[1].contains("name")) {
        if (!pages.set("/1/name", "Test") || !pages.currentModified() || !pages.undo() || pages.isModified()) {
          return 120 + category;
        }
      }
    }

    return 0;
  }

  if (pages.select(1) || !pages.document().is_null() || pages.category() != -1 || pages.canUndo()) {
    return 1;
  }

  std::error_code ec;
  const auto tmp = fs::temp_directory_path(ec);
  if (ec) {
    return 2;
  }

  const auto root = tmp / ("ore-pages-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!fs::create_directory(root, ec)) {
    return 3;
  }

  Fixture fixture{root};
  const auto data = root / "data";
  if (!fs::create_directory(data, ec)) {
    return 4;
  }

  pages.setDirectory(data);
  if (pages.extensionsEnabled() || pages.select(15) || pages.select(16) || pages.select(17) || pages.select(18) || pages.select(19) || !fs::create_directory(root / "oreconfig", ec)) {
    return 41;
  }

  if (!pages.extensionsEnabled() || pages.select(1) || pages.select(0) || pages.select(3) || pages.select(10) || pages.select(20)) {
    return 5;
  }

  const auto system = data / "System.json";
  const auto classes = data / "Classes.json";
  const auto events = data / "CommonEvents.json";
  std::ofstream(system) << R"({"gameTitle":"Test","terms":{"messages":{"new":"Old"}},"variables":["","a"],"switches":["","on"],"elements":["","Fire"],"private":{"x/y~z":1}})";
  std::ofstream(classes) << R"([null,{"id":1,"name":"Hero","mix":[true,3.5,null],"custom":17},null])";
  std::ofstream(events) << R"([null,{"id":1,"name":"Test","list":[{"code":0,"indent":0,"parameters":[]}]}])";
  editor::DatabasePages::Names switches, variables;
  if (!pages.select(1) || !pages.readNames(false, switches) || switches[1] != "on" || !pages.readNames(true, variables) || variables[1] != "a" || pages.file() != classes) {
    return 201;
  }

  const editor::DatabasePages::Names changed{{1, "Gate"}, {2, "Bridge"}};
  if (!pages.setNames(false, switches, changed) || pages.file() != classes || pages.canUndo() || !pages.isModified() || read(system)["switches"].size() != 2) {
    return 202;
  }

  if (pages.setNames(false, switches, changed) || pages.setNames(false, changed, {{1, "first"}, {3, "gap"}}) || !pages.readNames(false, switches) || switches != changed) {
    return 203;
  }

  if (!pages.select(12) || pages.document()["switches"] != Json::array({"", "Gate", "Bridge"}) || !pages.undo() || pages.isModified() || !pages.undo(true) || !pages.undo()) {
    return 204;
  }

  if (!pages.select(12) || !pages.set("/private/x~1y~0z", 8) || !pages.select(13) || !pages.set("/elements/1", "Water") || !pages.select(14) || !pages.set("/terms/messages/new", "New")) {
    return 6;
  }

  if (!pages.select(17) || !pages.set("/variables/1", "Coins") || !pages.select(12) || pages.document()["elements"][1] != "Water" || !pages.undo() || pages.document()["variables"][1] != "a") {
    return 7;
  }

  if (!pages.selectMapping(11) || pages.file() != events || pages.currentModified() || !pages.isModified() || !pages.set("/1/name", "Event") || !pages.select(11) || !pages.undo() ||
      !pages.undo(true)) {
    return 8;
  }

  if (!pages.select(1) || pages.set("/1/id", 2) || pages.set("/1/name", 7) || pages.set("/1/mix/01", 0) || pages.set("/1/x~", 0) || pages.set("/1/mix/9999999999999999999999", 0) ||
      pages.set("foo", 0) || pages.set("/1/custom", std::numeric_limits<double>::infinity())) {
    return 9;
  }

  if (!pages.set("/1/name", "Hero") || pages.canUndo() || !pages.set("/1/mix/-", "new") || !pages.set("/1/add", false) || !pages.set("/2", Json{{"id", 2}, {"name", "Mage"}})) {
    return 10;
  }

  auto more = pages.document();
  more.push_back(nullptr);
  if (!pages.set("", more) || !pages.undo() || pages.document().size() != 3 || !pages.currentModified() || !pages.undo(true) || !pages.save() || pages.isModified()) {
    return 11;
  }

  if (read(classes) != more || read(system)["private"]["x/y~z"] != 8 || read(events)[1]["name"] != "Event") {
    return 12;
  }

  if (!pages.undo() || !pages.isModified() || !pages.undo(true) || pages.isModified()) {
    return 13;
  }

  if (!pages.set("/1/mix", Json::array({false})) || !pages.select(12) || !pages.set("/gameTitle", "Changed")) {
    return 14;
  }

  std::ofstream(system) << "conflict";
  if (pages.save() || pages.error().empty() || !pages.currentModified() || read(classes) != more || pages.reload() || pages.document()["gameTitle"] != "Changed") {
    return 15;
  }

  pages.discard();
  if (pages.isModified() || pages.canUndo() || pages.document()["gameTitle"] != "Test" || !pages.select(1) || pages.document() != more) {
    return 16;
  }

  // Optional ORE files are only materialized by an explicit save.
  for (int page : {15, 16, 18, 19}) {
    if (!pages.select(page) || pages.currentModified() || fs::exists(pages.file(), ec)) {
      return 17;
    }
  }

  if (!pages.save() || fs::exists(root / "locales", ec)) {
    return 18;
  }

  if (!pages.select(15) || pages.set("/actors/-", Json::array({1, 2})) || !pages.set("/actors/-", Json::array({1, "ACTOR_HERO"}))) {
    return 19;
  }

  if (!pages.select(16) || !pages.set("/templates/-", Json{{"id", 1}, {"name", "Tint"}, {"type", 1}, {"commands", ""}, {"parameters", {1, 2}}}) || pages.set("/templates/0/type", 4)) {
    return 20;
  }

  if (!pages.select(18) || pages.set("/docs/0/names/-", "Intro") || !pages.set("/docs/0", Json{{"names", {"Intro"}}, {"texts", {"Read this"}}})) {
    return 21;
  }

  if (pages.selectLocale("../scripts", 1) || pages.selectLocale("en", 0) || !pages.selectLocale("ja", 2) || !pages.set("/a~1b", "地図") || !pages.select(19) || !pages.set("/a~1b", "Map") ||
      !pages.save()) {
    return 22;
  }

  if (read(root / "locales" / "ja" / "Map0002.json")["a/b"] != "地図" || read(root / "locales" / "en" / "Map0001.json")["a/b"] != "Map" ||
      read(data / "Constants.json")["actors"][0][1] != "ACTOR_HERO" || read(root / "oreconfig" / "Documentation.json")["docs"][0]["texts"][0] != "Read this") {
    return 23;
  }

  pages.setDirectory(data);
  if (!pages.select(16) || pages.document()["templates"][0]["name"] != "Tint" || pages.canUndo()) {
    return 24;
  }

  for (int index = 0; index < 160; ++index) {
    if (!pages.set("/templates/0/id", index + 2)) {
      return 25;
    }
  }

  for (int index = 0; index < 128; ++index) {
    if (!pages.undo()) {
      return 26;
    }
  }

  if (pages.canUndo() || !pages.isModified()) {
    return 27;
  }

  pages.discard();
  if (pages.document()["templates"][0]["id"] != 1) {
    return 28;
  }

  fs::create_directory_symlink(data, root / "locales" / "alias", ec);
  if (!ec && pages.selectLocale("alias", 1)) {
    return 29;
  }

  return 0;
}
