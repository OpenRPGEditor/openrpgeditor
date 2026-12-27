#include "Editor/Database/GameConstants.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <source_location>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Game constants check failed at line %u\n", location.line());
    std::exit(EXIT_FAILURE);
  }
}

struct Fixture {
  fs::path path;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void exercise() {
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-constants-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  require(!ec && fs::create_directories(root / "data", ec));
  Fixture fixture{root};
  require(fs::create_directory(root / "oreconfig", ec));
  const auto system = root / "data/System.json";
  const auto json = root / "data/Constants.json";
  const auto js = root / "js/Constants.js";
  std::ofstream(system) << R"({"variables":["","First","Next","Third"],"switches":["","Light"]})";
  std::ofstream(json) << R"({"variables":[[1,"ONE"],[2,"TWO"]],"other":{"keep":23}})";
  editor::DatabasePages pages;
  pages.setDirectory(root / "data");
  editor::GameConstants editor(pages);
  const glacier::Rect area{15, 24, 960, 625};
  editor.setGeometry(area);
  const auto open = [&](int page) {
    require(pages.select(page));
    editor.refresh();
  };

  const auto find = [&]<class T>(std::string_view name) {
    auto* widget = dynamic_cast<T*>(editor.findChild(name));
    require(widget != nullptr);
    return widget;
  };

  const auto click = [&](glacier::Rect rect) {
    const auto p = glacier::util::rectCenter(rect);
    require(area.contains(p));
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle({.type = type, .x = p.x, .y = p.y, .button = 1}, area);
    }
  };

  const auto read = [](const auto& path) {
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>(input), {});
  };

  open(12);
  require(pages.set("/variables/1", "Edited */ entry"));
  open(15);
  auto* table = find.operator()<glacier::TableView>("entries");
  auto* alias = find.operator()<glacier::LineEdit>("alias");
  const auto press = [&](std::string_view id) {
    click(find.operator()<glacier::PushButton>(id)->geometry());
  };

  require(table->rowCount() == 2 && alias->text() == "ONE");
  alias->setText("STALE");
  require(pages.reload());
  press("apply");
  require(!pages.currentModified() && alias->text() == "ONE");
  editor.filter("two", false);
  require(table->rowCount() == 1 && alias->text() == "TWO");
  editor.filter("", false);
  require(table->selectedRow() == 1 && alias->text() == "TWO");

  press("add");
  require(alias->text() == "VARIABLE_0003");
  press("add");
  require(table->selectedRow() == 1 && alias->text() == "TWO");
  press("add");
  require(editor.handle({.type = KeyEscape}, area));
  require(table->selectedRow() == 1 && alias->text() == "TWO");

  // Both aliases match O. After renaming the second, Remove must still target it.
  editor.filter("O", false);
  require(table->rowCount() == 2 && alias->text() == "TWO");
  alias->setText("NEXT_KEY");
  press("apply");
  require(table->rowCount() == 2 && alias->text() == "NEXT_KEY");
  press("remove");
  require(pages.document().at("variables") == Json::array({Json::array({1, "ONE"})}));
  require(pages.undo() && pages.undo() && !pages.currentModified());

  editor.filter("", false);
  editor.refresh();
  press("add");
  editor.filter("VARIABLE_", false);
  require(alias->text() == "VARIABLE_0003");
  alias->setText("THIRD");
  press("apply");
  require(table->rowCount() == 1 && alias->text() == "THIRD");
  editor.filter("one", false);
  require(table->rowCount() == 1 && alias->text() == "ONE");
  require(pages.undo() && !pages.currentModified());
  editor.refresh();

  constexpr std::string_view variables = "/variables";
  const auto reordered = Json::parse(R"([[2,"TWO"],[1,"ONE"]])", nullptr, false);
  editor.filter("ONE", false);
  require(table->rowCount() == 1 && pages.set(variables, reordered));
  press("remove");
  require(pages.document().at("variables") == Json::array({Json::array({2, "TWO"})}));
  require(pages.undo() && pages.undo());
  editor.refresh();
  require(pages.set("/variables/0/1", "NEWER"));
  alias->setText("OLD_DRAFT");
  press("apply");
  require(pages.document().at("variables").front().at(1) == "NEWER" && table->rowCount() == 0);
  require(pages.undo() && !pages.currentModified());
  editor.refresh();

  editor.filter("Edited", true);
  require(table->rowCount() == 1);
  editor.filter("", false);
  alias->setText("TWO");
  press("apply");
  require(!pages.currentModified());
  alias->setText("bogus;");
  press("apply");
  require(!pages.currentModified());
  alias->setText("2_BATS");
  press("apply");
  require(pages.document()["variables"][0][1] == "2_BATS");
  press("add");
  require(table->rowCount() == 1 && alias->text() == "VARIABLE_0003");
  press("apply");
  require(pages.document()["variables"].size() == 3);
  press("remove");
  require(pages.document()["variables"].size() == 2);
  require(pages.undo());
  editor.refresh();
  press("save");
  require(!pages.currentModified() && pages.isModified());
  require(!fs::exists(js, ec));
  require(read(system).contains("First"));
  require(Json::parse(read(json), nullptr, false)["other"]["keep"] == 23);
  press("generate");
  require(read(js).contains("const VAR_2_BATS = 1;") && read(js).contains("Edited * / entry"));
  auto* tabs = find.operator()<glacier::TabWidget>("sections");
  tabs->setCurrentIndex(1);
  press("add");
  press("apply");
  const auto* automatic = find.operator()<glacier::CheckBox>("generateJS");
  require(fs::remove(root / "oreconfig", ec));
  click(automatic->geometry());
  require(!automatic->isChecked() && !pages.document().value("generateJS", false));
  require(fs::create_directory(root / "oreconfig", ec));
  click(automatic->geometry());
  require(pages.document().value("generateJS", false));
  open(12);
  require(pages.save());
  require(read(js).contains("const SW_SWITCH_0001 = 1;"));
  open(15);
  auto saved = read(json);
  auto script = read(js);
  require(pages.set("/variables/1/0", 1));
  require(!pages.save() && !pages.generateConstants());
  require(read(json) == saved && read(js) == script);
  require(pages.undo());
  require(pages.set("/variables/0/1", "NEW_NAME"));
  fs::rename(root / "js", root / "old", ec);
  require(!ec);
  std::ofstream(root / "js") << "occupied";
  require(!pages.save() && pages.currentModified() && read(json) == saved);
  require(fs::remove(root / "js", ec) && pages.save());
  require(read(js).contains("const VAR_NEW_NAME = 1;"));
}
} // namespace

int main() {
  exercise();
}
