#include "Editor/Database/GameConstants.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace {
namespace fs = std::filesystem;
using Json = editor::DatabasePages::Json;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "Game constants check failed at line {}", location.line());
    std::exit(EXIT_FAILURE); // NOLINT(concurrency-mt-unsafe) End this single-threaded test on failure.
  }
}

struct Fixture {
  explicit Fixture(fs::path root)
  : path(std::move(root)) {}

  Fixture(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture& operator=(Fixture&&) = delete;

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
  const Fixture fixture{root};
  require(fs::create_directory(root / "oreconfig", ec));
  const auto system = root / "data/System.json";
  const auto json = root / "data/Constants.json";
  const auto js = root / "js/Constants.js";
  std::ofstream(system) << R"({"variables":["","First","Next","Third"],"switches":["","Light"]})";
  std::ofstream(json) << R"({"variables":[[1,"ONE"],[2,"TWO"]],"other":{"keep":23}})";
  editor::DatabasePages pages;
  pages.setDirectory(root / "data");
  editor::GameConstants editor(pages);
  const glacier::Rect area{.x = 15, .y = 24, .width = 960, .height = 625};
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
    const auto center = glacier::util::rectCenter(rect);
    require(area.contains(center));
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      editor.handle({.type = type, .x = center.x, .y = center.y, .button = 1}, area);
    }
  };

  const auto read = [](const auto& path) {
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>(input), {});
  };

  open(12);
  require(pages.set("/variables/1", "Edited */ entry"));
  open(15);
  const auto* table = find.operator()<glacier::TableView>("entries");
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
  const auto* apply = find.operator()<glacier::PushButton>("apply");
  const auto* summary = find.operator()<glacier::Label>("summary");
  editor.setEnabled(false);
  editor.refresh();
  editor.setEnabled(true);
  require(apply->isEnabled());
  editor.filter("ONE", false);
  require(table->rowCount() == 1 && apply->isEnabled());
  click(alias->geometry());
  require(editor.handle({.type = KeySelectAll}, area));
  require(editor.handle({.type = TextInput, .text = "TWO"}, area));
  require(!apply->isEnabled() && summary->text().contains("already exported"));
  require(editor.handle({.type = KeyEnter}, area) && !pages.currentModified());
  press("apply");
  require(!pages.currentModified());
  alias->setText("");
  require(!apply->isEnabled());
  alias->setText("bogus;");
  require(!apply->isEnabled() && summary->text().contains("underscores"));
  press("apply");
  require(!pages.currentModified());
  editor.filter("", false);
  alias->setText("2_BATS");
  require(apply->isEnabled() && summary->text().contains("Constants.js prefix"));
  press("apply");
  require(pages.document().at("variables").front().at(1) == "2_BATS");
  press("add");
  require(table->rowCount() == 1 && alias->text() == "VARIABLE_0003");
  alias->setText("TWO");
  require(!apply->isEnabled());
  alias->setText("VARIABLE_0003");
  require(apply->isEnabled());
  press("apply");
  require(pages.document().at("variables").size() == 3);
  press("remove");
  require(pages.document().at("variables").size() == 2);
  require(pages.undo());
  editor.refresh();
  press("save");
  require(!pages.currentModified() && pages.isModified());
  require(!fs::exists(js, ec));
  require(read(system).contains("First"));
  require(Json::parse(read(json), nullptr, false).at("other").at("keep") == 23);
  press("generate");
  require(read(js).contains("const VAR_2_BATS = 1;") && read(js).contains("Edited * / entry"));
  auto* tabs = find.operator()<glacier::TabWidget>("sections");
  const auto selectSection = [&](int index) {
    for (int step = 0; step < tabs->count(); ++step) {
      const auto tab = tabs->tabRect(index);
      const auto center = glacier::util::rectCenter(tab);
      if (tabs->tabAt(center) == index) {
        click(tab);
        require(tabs->currentIndex() == index);
        return;
      }

      const bool forward = center.x > glacier::util::rectCenter(tabs->geometry()).x;
      click(tabs->scrollButtonRect(forward));
    }

    require(false);
  };

  selectSection(1);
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
  const auto saved = read(json);
  const auto script = read(js);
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

  // Use the same ID in every section to catch edits routed to a stale group.
  Json exports = pages.document();
  for (const auto& group : editor::constants::gkGroups) {
    exports.update(Json{{group.key, Json::array({Json::array({1, group.fallback})})}});
  }

  require(pages.set("", exports));
  editor.refresh();
  require(tabs->count() == std::ssize(editor::constants::gkGroups));
  for (int index = 0; index < tabs->count(); ++index) {
    selectSection(index);
    const auto& group = editor::constants::gkGroups.at(static_cast<std::size_t>(index));
    require(table->rowCount() == 1 && alias->text() == group.fallback);
    click(alias->geometry());
    require(editor.handle({.type = KeySelectAll, .control = true}, area));
    const auto name = std::format("{}_EDIT", group.fallback);
    require(editor.handle({.type = TextInput, .text = name}, area));
    require(editor.handle({.type = KeyEnter}, area));
    exports.at(group.key).front().at(1) = name;
    require(pages.document() == exports);
  }

  press("save");
  require(!pages.currentModified() && pages.reload() && pages.document() == exports);
  editor.refresh();
  const auto generated = read(js);
  for (int index = tabs->count() - 1; index >= 0; --index) {
    selectSection(index);
    const auto& group = editor::constants::gkGroups.at(static_cast<std::size_t>(index));
    const auto name = std::format("{}_EDIT", group.fallback);
    require(alias->text() == name && generated.contains(std::format("const {}{} = 1;", group.prefix, name)));
    press("remove");
    require(pages.document().at(group.key).empty());
    require(pages.undo() && pages.document() == exports && !pages.currentModified());
    editor.refresh();
  }
}
} // namespace

int main() {
  exercise();
}
