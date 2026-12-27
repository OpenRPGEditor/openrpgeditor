#include "Editor/Scripting/Plugins/PluginManager.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <string>
#include <string_view>
#include <system_error>

int main() {
  namespace fs = std::filesystem;
  using Json = nlohmann::ordered_json;
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec) / std::format("ore-manager-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto plugins = temp / "plugins";
  if (ec || !fs::create_directories(plugins, ec)) {
    return 1;
  }

  const auto make = [&](std::string_view name, std::string_view meta) {
    const auto root = plugins / name;
    fs::create_directories(root / "src", ec);
    std::ofstream(root / "meta.json") << meta;
    std::ofstream(root / "src/main.as") << "void buildUi(){}";
  };

  make("forecast", R"({"name":"Forecast","identifier":"ore.forecast","version":"1.3","custom":12,"dependencies":["ore.effects ^1.0","ore.palette ^1.0"]})");
  make("palette", R"({"name":"Palette","identifier":"ore.palette","version":"1.1.0","type":"library"})");
  make("broken", R"({"identifier":false})");
  editor::PluginManager manager(temp / "config");
  manager.setGeometry({.width = 1080, .height = 720});
  auto* list = dynamic_cast<glacier::TableView*>(manager.findChild("plugins"));
  auto* details = dynamic_cast<glacier::TableView*>(manager.findChild("details"));
  auto* sections = dynamic_cast<glacier::TabWidget*>(manager.findChild("sections"));
  auto* name = dynamic_cast<glacier::LineEdit*>(manager.findChild("name"));
  auto* description = dynamic_cast<glacier::TextEdit*>(manager.findChild("description"));
  auto* version = dynamic_cast<glacier::LineEdit*>(manager.findChild("version"));
  auto* enabled = dynamic_cast<glacier::CheckBox*>(manager.findChild("enabled"));
  const auto* shaders = dynamic_cast<const glacier::CheckBox*>(manager.findChild("shaders"));
  auto* load = dynamic_cast<glacier::PushButton*>(manager.findChild("load"));
  if (list == nullptr || details == nullptr || sections == nullptr || name == nullptr || description == nullptr || version == nullptr || enabled == nullptr || shaders == nullptr || load == nullptr) {
    return 2;
  }

  auto* ok = dynamic_cast<glacier::PushButton*>(manager.findChild("ok"));
  auto* cancel = dynamic_cast<glacier::PushButton*>(manager.findChild("cancel"));
  auto* save = dynamic_cast<glacier::PushButton*>(manager.findChild("apply"));
  const auto* footer = dynamic_cast<const glacier::Widget*>(manager.findChild("footer"));
  if (ok == nullptr || cancel == nullptr || save == nullptr || footer == nullptr || footer->layout() == nullptr) {
    return 51;
  }

  const glacier::DialogButtonBox::Buttons buttons{ok, cancel, save};
  const auto original = glacier::DialogButtonBox::userAlignment();
  using enum glacier::LayoutDirection;
  for (const auto direction : {LeftToRight, RightToLeft}) {
    manager.setLayoutDirection(direction);
    for (const auto alignment : {glacier::DialogAlignment::Left, glacier::DialogAlignment::Right}) {
      glacier::DialogButtonBox::setUserAlignment(alignment);
      manager.setGeometry({.x = 27, .y = 38, .width = 896, .height = 568});
      const auto bounds = footer->geometry();
      const auto style = glacier::DialogButtonBox{}.metrics();
      float edge = bounds.x;
      for (const auto role : style.order) {
        const auto* button = buttons.at(static_cast<std::size_t>(role));
        const auto box = footer->visualRect(button->geometry());
        if (button->parentWidget() != footer || box.x < edge || box.width < style.width || !bounds.contains(box.pos()) || !bounds.contains({.x = box.right(), .y = box.bottom()})) {
          return 52;
        }

        edge = box.right();
      }

      const auto first = footer->visualRect(buttons.at(static_cast<std::size_t>(style.order.front()))->geometry());
      if ((alignment == glacier::DialogAlignment::Left && std::abs(first.x - bounds.x) > .01F) || (alignment == glacier::DialogAlignment::Right && std::abs(edge - bounds.right()) > .01F)) {
        return 53;
      }
    }
  }

  glacier::DialogButtonBox::setUserAlignment(original);
  manager.setLayoutDirection(LeftToRight);
  manager.setGeometry({.width = 1080, .height = 720});

  int loads = 0;
  manager.setLoader([&](const fs::path& path, glacier::DiagnosticBag& diagnostics) {
    ++loads;
    diagnostics.info("Loading");
    return path == plugins / "forecast/meta.json";
  });

  manager.discover(plugins, plugins);
  if (list->rowCount() != 6 || loads != 0) {
    return 3;
  }

  const auto click = [&](glacier::Rect bounds) {
    const auto center = glacier::util::rectCenter(bounds);
    using enum glacier::render::InputEventType;
    manager.handleEvent({.type = MouseMove, .x = center.x, .y = center.y});
    for (auto type : {MouseDown, MouseUp}) {
      manager.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1});
    }
  };

  const auto select = [&](std::string_view title) {
    for (int row = 0; row < list->rowCount(); ++row) {
      if (list->cellText(row, 0) == title) {
        click(list->rowRect(row));
        if (list->selectedRow() != row) {
          return -1;
        }

        return row;
      }
    }

    return -1;
  };

  if (select("ORE Core") < 0 || enabled->isEnabled() || name->isEnabled() || description->isEnabled()) {
    return 4;
  }

  if (select("Dungeon Generator") < 0 || enabled->isEnabled() || name->isEnabled() || load->isEnabled()) {
    return 41;
  }

  const auto effects = select("ORE Effects");
  if (effects < 0 || list->cellText(effects, 2) != "Ready" || !enabled->isChecked() || enabled->isEnabled() || name->isEnabled() || load->isEnabled() || shaders->isEnabled()) {
    return 49;
  }

  click(sections->tabRect(2));
  if (details->rowCount() != 2 || details->cellText(1, 0) != "src/main.as") {
    return 50;
  }

  click(sections->tabRect(0));
  const auto library = select("Palette");
  if (library < 0 || select("Forecast") <= library || list->selectedRow() <= effects || !enabled->isEnabled() || !load->isEnabled() || shaders->isEnabled()) {
    return 5;
  }

  const auto* open = dynamic_cast<const glacier::PushButton*>(manager.findChild("open"));
  const auto* reload = dynamic_cast<const glacier::PushButton*>(manager.findChild("reload"));
  if (open == nullptr || reload == nullptr) {
    return 58;
  }

  fs::path requested;
  manager.openRequested.connect([&](const fs::path& path) {
    requested = path;
  });
  click(open->geometry());
  if (requested != plugins / "forecast/meta.json") {
    return 59;
  }

  int closes = 0;
  manager.closeRequested.connect([&] {
    ++closes;
  });
  name->setText("Keep this draft");
  if (!manager.modified() || !save->isEnabled()) {
    return 54;
  }

  click(reload->geometry());
  if (!manager.modified() || name->text() != "Keep this draft") {
    return 60;
  }

  for (const auto* button : buttons) {
    using enum glacier::render::InputEventType;
    const auto point = glacier::util::rectCenter(button->geometry());
    manager.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true});
    if (!button->isPressed() || closes != 0 || !manager.modified()) {
      return 55;
    }

    manager.handleEvent({.type = MouseMove, .x = -1, .y = -1, .leftButtonHeld = true});
    manager.handleEvent({.type = MouseUp, .x = -1, .y = -1, .button = 1, .leftButtonHeld = false});
    if (button->isPressed() || closes != 0 || !manager.modified() || name->text() != "Keep this draft") {
      return 56;
    }
  }

  click(cancel->geometry());
  if (closes != 1 || manager.modified() || select("Forecast") < 0 || name->text() != "Forecast") {
    return 57;
  }

  click(sections->tabRect(1));
  if (details->rowCount() != 3 || details->cellText(1, 0) != "ore.effects" || details->cellText(1, 3) != "Yes" || details->cellText(2, 0) != "ore.palette") {
    return 6;
  }

  click(sections->tabRect(2));
  if (details->rowCount() != 2) {
    return 7;
  }

  click(load->geometry());
  if (loads != 1 || sections->currentIndex() != 3 || details->rowCount() != 2) {
    return 8;
  }

  name->setText("Wind");
  constexpr auto summary = "Forecast for today\n風と雨";
  description->setText(summary);
  version->setText("broken");
  click(ok->geometry());
  if (!manager.modified() || closes != 1 || load->isEnabled()) {
    return 9;
  }

  if (select("Palette") < 0) {
    return 10;
  }

  click(enabled->geometry());
  if (enabled->isChecked()) {
    return 61;
  }

  name->setText("New Palette");
  click(save->geometry());
  if (!manager.modified() || closes != 1) {
    return 11;
  }

  std::ifstream palette(plugins / "palette/meta.json");
  const auto unchanged = Json::parse(palette, nullptr, false);
  palette.close();
  if (unchanged.value("name", "") != "Palette" || fs::exists(temp / "config/plugins.ini", ec) || fs::exists(temp / "config/plugins.json", ec)) {
    std::println(stderr, "Failed Apply wrote a sibling manifest or preference");
    return 62;
  }

  name->setText("Palette");
  if (select("Forecast *") < 0 || name->text() != "Wind" || description->text() != summary) {
    return 12;
  }

  version->setText("2.1");
  const auto prefs = temp / "config/plugins.json";
  fs::create_directories(prefs.parent_path(), ec);
  std::ofstream(prefs) << R"({"external":true})";
  click(save->geometry());
  std::ifstream current(plugins / "forecast/meta.json");
  const auto untouched = Json::parse(current, nullptr, false);
  current.close();
  if (!manager.modified() || untouched.value("name", "") != "Forecast" || name->text() != "Wind" || !fs::remove(prefs, ec)) {
    return 65;
  }

  click(save->geometry());
  if (closes != 1 || manager.modified() || select("Wind") < 0 || load->isEnabled()) {
    return 13;
  }

  const auto manifest = plugins / "forecast/meta.json";
  std::ifstream stream(manifest);
  const auto saved = Json::parse(stream, nullptr, false);
  stream.close();
  if (!saved.is_object() || saved.at("name") != "Wind" || saved.at("description") != summary || saved.at("version") != "2.1.0" || saved.at("custom") != 12 || !saved.contains("last-modified")) {
    return 14;
  }

  if (!fs::is_regular_file(prefs, ec)) {
    return 66;
  }

  // The previous manager wrote JSON under an .ini filename.
  fs::rename(prefs, temp / "config/plugins.ini", ec);
  if (ec) {
    return 67;
  }

  click(ok->geometry());
  if (closes != 2) {
    return 63;
  }

  manager.discover(plugins, {});
  if (select("Palette") < 0 || enabled->isChecked()) {
    return 15;
  }

  click(enabled->geometry());
  click(save->geometry());
  if (!fs::is_regular_file(prefs, ec) || !enabled->isChecked() || manager.modified()) {
    return 68;
  }

  click(enabled->geometry());
  click(save->geometry());
  if (select("Wind") < 0 || description->text() != summary) {
    return 16;
  }

  make("added", R"({"name":"Additional","identifier":"ore.additional","version":"1.0.0"})");
  click(reload->geometry());
  if (select("Additional") < 0 || select("Wind") < 0) {
    return 64;
  }

  fs::remove_all(plugins / "added", ec);
  name->setText("Draft");
  std::ofstream(manifest) << R"({"name":"External","identifier":"ore.forecast"})";
  if (manager.save() || !manager.modified()) {
    return 17;
  }

  manager.handleEvent({.type = glacier::render::InputEventType::KeyEscape});
  if (manager.modified() || select("External") < 0 || name->text() != "External") {
    return 18;
  }

  if (select("broken") < 0 || enabled->isEnabled()) {
    return 19;
  }

  std::string error;
  if (PluginInfo::parse({{"identifier", "ok"}, {"dependencies", Json::array({{{"identifier", "x"}, {"optional", 0}}})}}, error) || error.empty()) {
    return 20;
  }
#ifdef __linux__
  if (setenv("XDG_DATA_HOME", temp.c_str(), 1) != 0 || setenv("XDG_CONFIG_HOME", temp.c_str(), 1) != 0) {
    return 25;
  }

  const auto installed = ore::script::PluginPaths::user();
  make("linked", R"({"name":"Linked","identifier":"ore.linked","version":"1.0.0"})");
  fs::create_directories(installed, ec);
  fs::create_directory_symlink(plugins / "linked", installed / "example", ec);
  if (ec) {
    return 26;
  }

  int restarts = 0;
  int revocations = 0;
  bool allowed = false;
  fs::path loadedPath;
  manager.setLoader(
      [&](const fs::path& path, glacier::DiagnosticBag&) {
        ++restarts;
        loadedPath = path;
        allowed = manager.shadersAllowed(path);
        return true;
      },
      [&](const fs::path& path) {
        if (path == loadedPath) {
          ++revocations;
        }
      });

  manager.discover({}, installed);
  if (select("Linked") < 0) {
    return 27;
  }

  click(load->geometry());
  if (loadedPath != installed / "example/meta.json") {
    return 28;
  }

  if (!shaders->isEnabled() || shaders->isChecked() || manager.shadersAllowed(loadedPath)) {
    return 43;
  }

  click(shaders->geometry());
  if (!manager.modified() || manager.shadersAllowed(loadedPath)) {
    return 44;
  }

  manager.handleEvent({.type = glacier::render::InputEventType::KeyEscape});
  if (manager.modified() || shaders->isChecked() || allowed || restarts != 1 || revocations != 0) {
    return 45;
  }

  click(shaders->geometry());
  if (!manager.save() || !allowed || restarts != 2 || revocations != 1 || !manager.shadersAllowed(loadedPath) || manager.shadersAllowed(plugins / "linked/meta.json")) {
    return 46;
  }

  manager.discover({}, installed);
  if (select("Linked") < 0 || !shaders->isChecked()) {
    return 47;
  }

  // A linked checkout cannot transfer its grant to another installation.
  fs::rename(installed / "example", installed / "previous", ec);
  if (ec) {
    return 58;
  }

  fs::create_directory_symlink(plugins / "forecast", installed / "example", ec);
  if (ec || manager.shadersAllowed(loadedPath)) {
    return 59;
  }

  fs::rename(installed / "example", installed / "untrusted", ec);
  if (ec) {
    return 60;
  }

  fs::rename(installed / "previous", installed / "example", ec);
  if (ec || !manager.shadersAllowed(loadedPath)) {
    return 61;
  }

  fs::remove(installed / "untrusted", ec);
  if (ec) {
    return 62;
  }

  click(shaders->geometry());
  if (!manager.save() || allowed || restarts != 3 || revocations != 2 || manager.shadersAllowed(loadedPath)) {
    return 48;
  }

  // The installation is a symlink to a development checkout. A scan of the project
  // must not replace the path used by the sandbox or activate project-only code.
  const auto install = [&](std::string_view folder, std::string_view meta) {
    fs::create_directories(installed / folder / "src", ec);
    std::ofstream(installed / folder / "meta.json") << meta;
    std::ofstream(installed / folder / "src/main.as") << "void buildUi(){}";
  };

  install("impostor", R"({"name":"Impostor","identifier":"ore.dungeon"})");
  install("fake-effects", R"({"name":"Fake Effects","identifier":"ore.effects","type":"library"})");
  install("child", R"({"name":"Child","identifier":"ore.child","dependencies":["ore.linked","ore.effects ^1.0"]})");
  install("failure", R"({"name":"Failure","identifier":"ore.failure"})");
  install("blocked", R"({"name":"Blocked","identifier":"ore.blocked","dependencies":["ore.failure"]})");
  install("project-dependent", R"({"name":"Needs project","identifier":"ore.needs-project","dependencies":["ore.forecast"]})");
  install("off", R"({"name":"Off","identifier":"ore.off"})");
  const auto config = temp / "startup";
  editor::PluginManager startup(config);
  auto* rows = dynamic_cast<glacier::TableView*>(startup.findChild("plugins"));
  auto* toggle = dynamic_cast<glacier::CheckBox*>(startup.findChild("enabled"));
  auto* apply = dynamic_cast<glacier::PushButton*>(startup.findChild("apply"));
  auto* log = dynamic_cast<glacier::TableView*>(startup.findChild("details"));
  auto* tabs = dynamic_cast<glacier::TabWidget*>(startup.findChild("sections"));
  if (ec || !rows || !toggle || !apply || !log || !tabs) {
    return 29;
  }

  const auto status = [&](std::string_view title) -> std::string {
    for (int i = 0; i < rows->rowCount(); ++i) {
      if (rows->cellText(i, 0) == title) {
        rows->setSelectedRow(i);
        return std::string(rows->cellText(i, 2));
      }
    }

    return {};
  };

  std::vector<fs::path> started;
  std::vector<fs::path> stopped;
  startup.setLoader(
      [&](const fs::path& path, glacier::DiagnosticBag& diagnostics) {
        started.push_back(path);
        if (path == installed / "failure/meta.json") {
          diagnostics.error("test failure");
          return false;
        }

        return true;
      },
      [&](const fs::path& path) {
        stopped.push_back(path);
      });
  startup.discover(plugins, installed);
  if (status("Off") != "Ready") {
    return 30;
  }

  toggle->setChecked(false);
  if (!startup.save() || !started.empty()) {
    return 31;
  }

  startup.startInstalled();
  startup.startInstalled();
  const auto linked = installed / "example/meta.json";
  const auto child = installed / "child/meta.json";
  const std::vector<fs::path> expected{installed / "failure/meta.json", linked, child};
  if (started != expected || !stopped.empty()) {
    return 32;
  }

  startup.discover(plugins, installed);
  if (status("Impostor") != "Invalid meta.json" || status("Dungeon Generator") != "Ready" || status("Fake Effects") != "Invalid meta.json" || status("ORE Effects") != "Ready") {
    return 42;
  }

  if (status("Linked") != "Loaded" || status("Child") != "Loaded" || status("Off") != "Disabled" || status("Blocked") != "Blocked" || status("Needs project") != "Missing dependency" ||
      status("Failure") != "Load error") {
    return 33;
  }

  tabs->setCurrentIndex(3);
  if (log->rowCount() != 2 || log->cellText(0, 0) != "test failure") {
    return 34;
  }

  if (status("Linked") != "Loaded") {
    return 35;
  }

  toggle->setChecked(false);
  apply->click();
  if (started != expected || stopped != std::vector<fs::path>{child, linked} || status("Linked") != "Disabled") {
    return 36;
  }

  toggle->setChecked(true);
  apply->click();
  if (started.size() != 5 || started[3] != linked || started[4] != child || status("Child") != "Loaded") {
    return 37;
  }

  if (status("Off") != "Disabled") {
    return 38;
  }

  toggle->setChecked(true);
  startup.handleEvent({.type = glacier::render::InputEventType::KeyEscape});
  if (status("Off") != "Disabled" || started.size() != 5) {
    return 39;
  }

  for (const auto& explicitPlugin : {linked, plugins / "linked", plugins / "linked/src/main.as"}) {
    editor::PluginManager explicitManager(config);
    started.clear();
    explicitManager.setLoader([&](const fs::path& path, glacier::DiagnosticBag&) {
      started.push_back(path);
      return true;
    });

    explicitManager.startInstalled(explicitPlugin);
    if (std::ranges::find(started, linked) != started.end() || std::ranges::find(started, child) == started.end() || std::ranges::find(started, installed / "off/meta.json") != started.end()) {
      return 40;
    }
  }

  fs::remove_all(plugins / "linked", ec);
#endif
  for (int i = 0; i < 90; ++i) {
    const auto id = std::format("plugin{}", i);
    make(id, Json{{"name", id}, {"identifier", id}}.dump());
  }

  manager.discover(plugins, plugins);
  if (list->rowCount() != 96) {
    return 22;
  }

  auto center = glacier::util::rectCenter(list->geometry());
  manager.handleEvent({.type = glacier::render::InputEventType::MouseMove, .x = center.x, .y = center.y});
  manager.handleEvent({.type = glacier::render::InputEventType::MouseWheel, .y = 100});
  if (list->firstVisibleRow() != 0) {
    return 24;
  }

  const auto selected = list->selectedRow();
  const auto x = list->geometry().right() - 5;
  const auto top = list->rowRect(list->firstVisibleRow()).y + 5;
  const auto end = list->geometry().bottom() - 1;
  using enum glacier::render::InputEventType;
  manager.handleEvent({.type = MouseMove, .x = x, .y = top});
  manager.handleEvent({.type = MouseDown, .x = x, .y = top, .button = 1, .leftButtonHeld = true});
  manager.handleEvent({.type = MouseMove, .x = x, .y = end, .leftButtonHeld = true});
  manager.handleEvent({.type = MouseUp, .x = x, .y = end, .button = 1, .leftButtonHeld = false});
  if (list->firstVisibleRow() == 0 || list->selectedRow() != selected) {
    return 23;
  }

  fs::remove_all(temp, ec);
  return ec ? 21 : 0;
}
