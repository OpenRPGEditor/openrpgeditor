#include "Database/ProjectFiles.hpp"
#include "Database/Versions.hpp"
#include "Editor/App/EditorCommandLine.hpp"
#include "Editor/App/EngineRequirements.hpp"
#include "Editor/App/StartupProject.hpp"
#include "Editor/App/SteamResolver.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/NewProjectDialog.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ProjectExtensions.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Settings.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
using ProjectFiles::InitialData;
using ProjectFiles::NewProject;

#define CHECK(expr)                                                                                                                                                                                    \
  if (const auto passed = static_cast<bool>(expr); !passed) {                                                                                                                                          \
    std::cerr << "Check failed at line " << __LINE__ << " (" << #expr << ")\n";                                                                                                                        \
    return false;                                                                                                                                                                                      \
  }

struct Fixture {
  fs::path root;

  explicit Fixture(fs::path folder)
  : root(std::move(folder)) {}

  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

Json read(const fs::path& file) {
  std::ifstream stream(file);
  return Json::parse(stream, nullptr, false);
}

bool starter(const fs::path& root, bool mz) {
  std::error_code ec;
  const auto folder = root / (mz ? "newdata" : "NewData");
  const std::string version = mz ? "RPGMZ 1.10.0" : "RPGMV 1.6.1";
  const NewProject blank{.directory = folder, .isMZ = mz, .version = version, .example = folder, .gameTitle = "Example", .initialData = InitialData::Blank, .locale = "ja_JP"};
  auto missing = blank;
  missing.example.clear();
  CHECK(!ProjectFiles::create(missing));
  missing.example = root / "absent" / folder.filename();
  CHECK(!ProjectFiles::create(missing));
  missing.allowMissingEngines = true;
  missing.initialData = InitialData::Basic;
  CHECK(!ProjectFiles::create(missing));
  CHECK(!fs::exists(folder, ec));
  const auto marker = ProjectFiles::create(blank);
  CHECK(marker);
  const auto data = read(folder / "data/System.json");
  CHECK(data.at("locale") == blank.locale);
  CHECK(data.at("windowTone") == Json::array({0, 0, 0, 0}));
  CHECK(data.contains("titleCommandWindow") == mz && data.contains("advanced") == mz);
  if (mz) {
    const auto& window = data.at("titleCommandWindow");
    CHECK(window.at("background") == 0 && window.at("offsetX") == 0 && window.at("offsetY") == 0);
    const auto& advanced = data.at("advanced");
    CHECK(advanced.at("windowOpacity") == 192 && advanced.at("fontSize") == 26);
    CHECK(advanced.at("fallbackFonts").is_string() && !advanced.at("fallbackFonts").get_ref<const std::string&>().empty());
  }

  const auto stored = ProjectFiles::readVersion(*marker);
  CHECK(stored && stored->version == version);
  editor::Project view;
  CHECK(!view.read(*marker).hasErrors() && view.isMZ() == mz && view.title == "Example");
  editor::MapTreeDocument tree;
  CHECK(tree.open(view) && !tree.isModified() && view.maps.size() == 1);
  editor::MapState canvas;
  CHECK(!canvas.load(view, view.maps.front()).hasErrors());
  CHECK(canvas.document.width == 17 && canvas.document.height == 13 && !canvas.isModified());
  CHECK(!fs::exists(folder / "oreconfig", ec));
  CHECK(!ProjectFiles::available(folder, mz, InitialData::Basic));

  std::ofstream(folder / "index.html") << "<!doctype html>";
  const auto core = folder / (mz ? "js/rmmz_core.js" : "js/rpg_core.js");
  std::ofstream(core) << R"(Utils.RPGMAKER_VERSION = "1.0.0)";
  CHECK(ProjectFiles::initialVersion(folder, mz, -1) == (mz ? KNOWN_RPG_MZ_VERSIONS.back() : KNOWN_RPG_MV_VERSIONS.back()));

  std::ofstream(core) << "Utils.RPGMAKER_VERSION = \"" << version.substr(6) << "\";";
  CHECK(ProjectFiles::initialVersion(folder, mz, -1) == version);
  CHECK(ProjectFiles::initialVersion(folder, mz, 0) == (mz ? "RPGMZ 1.0.0" : "RPGMV 1.0.0"));
  CHECK(ProjectFiles::available(folder, mz, InitialData::Basic));
  CHECK(!ProjectFiles::available(folder, !mz, InitialData::Basic));
  auto manifest = read(folder / "package.json");
  manifest.emplace("extension", 87);
  std::ofstream(folder / "package.json") << manifest;
  const auto basic = root / (mz ? "MZ sample" : "MV sample");
  NewProject request{.directory = basic, .isMZ = mz, .version = version, .example = folder, .gameTitle = "My New Game!", .extensionsEnabled = true, .initialData = InitialData::Basic};
  const auto sample = ProjectFiles::create(request);
  CHECK(sample && fs::is_directory(basic / "oreconfig", ec));
  CHECK(!view.read(*sample).hasErrors() && view.title == "My New Game!" && view.extensionsEnabled);
  const auto updated = read(basic / "package.json");
  CHECK(updated.at("extension") == 87 && updated.at("name") == "my-new-game" && updated.at("window").at("title") == "My New Game!");
  CHECK(read(folder / "data/System.json").at("gameTitle") == "Example" && read(folder / "package.json") == manifest);
  CHECK(!ProjectFiles::create(request) && read(basic / "package.json") == updated);

  request.directory = folder / "nested";
  CHECK(!ProjectFiles::create(request) && !fs::exists(request.directory, ec));
  request.directory = root / (mz ? "MZ empty" : "MV empty");
  CHECK(fs::create_directory(request.directory, ec) && !ProjectFiles::create(request) && fs::is_empty(request.directory, ec));
  request.directory = root / "cancelled";
  const std::stop_source cancel;
  cancel.request_stop();
  CHECK(!ProjectFiles::create(request, cancel.get_token()) && !fs::exists(request.directory, ec));
  request.initialData = InitialData::Tutorial;
  CHECK(!ProjectFiles::create(request) && !fs::exists(request.directory, ec));
  return true;
}

bool variants(const fs::path& root) {
  const auto folder = root / "newdata";
  std::error_code ec;
  const auto tutorial = root / "newdata-1";
  const auto maps = root / "newdata-2";
  const auto hd = root / "newdata-3";
  for (const auto& dir : {tutorial, maps, hd}) {
    CHECK(fs::create_directories(dir / "data", ec));
  }

  CHECK(fs::create_directories(tutorial / "lang/ja_JP/data", ec));
  CHECK(fs::create_directory(hd / "js", ec));
  std::ofstream(tutorial / "data/System_diff.json") << R"({"partyMembers":[1],"variables":["","Progress"],"extra":null})";
  std::ofstream(tutorial / "data/Items.json") << R"([null,{"id":1,"name":"Herb"}])";
  std::ofstream(tutorial / "lang/ja_JP/data/System_diff.json") << R"({"variables":["","進捗"]})";
  std::ofstream(tutorial / "lang/ja_JP/data/Items.json") << R"([null,{"id":1,"name":"薬草"}])";
  std::ofstream(maps / "data/System_diff.json") << R"({"startX":3,"startY":5})";
  std::ofstream(maps / "data/MapInfos.json") << R"([null,{"id":1,"name":"Field"},{"id":2,"name":"Village"}])";
  CHECK(fs::copy_file(folder / "data/Map001.json", maps / "data/Map002.json", ec));
  std::ofstream(hd / "data/System_diff.json") << R"({"advanced":{"screenWidth":1280,"screenHeight":720}})";
  std::ofstream(hd / "js/plugins.js") << "const $plugins = [];";
  NewProject project{.directory = root / "Tutorial", .isMZ = true, .version = "RPGMZ 1.10.0", .example = folder, .gameTitle = "Example 2", .initialData = InitialData::Tutorial, .locale = "ja_JP"};
  CHECK(ProjectFiles::create(project));
  const auto system = read(project.directory / "data/System.json");
  CHECK(system.at("gameTitle") == project.gameTitle && system.at("variables").at(1) == "進捗" && system.at("extra").is_null() && system.at("partyMembers").at(0) == 1);
  CHECK(read(project.directory / "data/Items.json").at(1).at("name") == "薬草");
  CHECK(!fs::exists(project.directory / "data/System_diff.json", ec) && !fs::exists(project.directory / "lang", ec));
  CHECK(read(folder / "data/Items.json") == Json::array({nullptr}));
  project.directory = root / "Map set";
  project.initialData = InitialData::MapSet;
  CHECK(ProjectFiles::create(project));
  CHECK(read(project.directory / "data/System.json").at("startX") == 3 && fs::is_regular_file(project.directory / "data/Map002.json", ec));
  project.directory = root / "HD";
  project.initialData = InitialData::HdLayout;
  CHECK(ProjectFiles::create(project));
  const auto settings = read(project.directory / "data/System.json").at("advanced");
  CHECK(settings.at("screenWidth") == 1280 && settings.at("screenHeight") == 720 && settings.at("uiAreaWidth") == 816);
  CHECK(read(project.directory / "package.json").at("window").at("width") == 1280 && fs::is_regular_file(project.directory / "js/plugins.js", ec));

  project.directory = root / "Invalid";
  project.locale = "../outside";
  CHECK(!ProjectFiles::create(project));
  project.locale.clear();
  std::ofstream(hd / "data/System_diff.json") << "[";
  CHECK(!ProjectFiles::create(project) && !fs::exists(project.directory, ec));
  project.initialData = InitialData::Basic;
  fs::create_symlink(folder / "package.json", folder / "unexpected", ec);
  if (!ec) {
    CHECK(!ProjectFiles::create(project) && !fs::exists(project.directory, ec));
    CHECK(fs::remove(folder / "unexpected", ec));
  }

  CHECK(fs::copy_file(root / "HD/data/System.json", hd / "data/System_diff.json", fs::copy_options::overwrite_existing, ec));
  std::ofstream(folder / "data/Map001.json") << "{}";
  CHECK(!ProjectFiles::create(project) && !fs::exists(project.directory, ec));
  for (fs::directory_iterator it(root, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
    CHECK(!it->path().filename().string().starts_with(".ore-new-"));
  }

  CHECK(!ec);
  CHECK(fs::copy_file(root / "MZ sample/data/Map001.json", folder / "data/Map001.json", fs::copy_options::overwrite_existing, ec));
  return true;
}

bool waitForCreation(editor::NewProjectDialog& dialog) {
  using std::chrono::steady_clock;
  const auto end = steady_clock::now() + std::chrono::seconds(10);
  while (dialog.busy() && steady_clock::now() < end) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    dialog.poll();
  }

  return !dialog.busy();
}

bool dialogChecks(const fs::path& root) {
  namespace render = glacier::render;
  using enum render::InputEventType;
  const editor::SteamResolver none(std::vector<fs::path>{});
  const glacier::Rect area{.width = 800, .height = 500};
  render::RendererConfig config;
  config.backend = render::BackendType::Null;
  render::Renderer renderer(config);
  editor::NewProjectDialog dialog;
  dialog.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  std::error_code ec;
  CHECK(fs::create_directory(root / "Project1", ec));
  glacier::Settings settings;
  settings.setValue("projectBaseDirectory", root.generic_string());
  CHECK(dialog.open(settings, &none) && !dialog.open(settings, &none));
  dialog.layout(area);
  auto* mv = dynamic_cast<glacier::RadioButton*>(dialog.findChild("mv"));
  auto* mz = dynamic_cast<glacier::RadioButton*>(dialog.findChild("mz"));
  auto* name = dynamic_cast<glacier::LineEdit*>(dialog.findChild("name"));
  auto* title = dynamic_cast<glacier::LineEdit*>(dialog.findChild("title"));
  auto* location = dynamic_cast<glacier::LineEdit*>(dialog.findChild("location"));
  auto* copy = dynamic_cast<glacier::CheckBox*>(dialog.findChild("copy"));
  auto* extensions = dynamic_cast<glacier::CheckBox*>(dialog.findChild("projectExtensions"));
  auto* initial = dynamic_cast<glacier::ComboBox*>(dialog.findChild("initial"));
  const auto* row = dynamic_cast<glacier::Widget*>(dialog.findChild("initialRow"));
  auto* ok = dynamic_cast<glacier::PushButton*>(dialog.findChild("ok"));
  auto* cancel = dynamic_cast<glacier::PushButton*>(dialog.findChild("cancel"));
  CHECK(mv && mz && name && title && location && copy && extensions && initial && row && ok && cancel);
  CHECK(extensions->isVisible() && extensions->isEnabled() && !extensions->isChecked());
  const auto click = [&](const glacier::Widget& button) {
    const auto point = glacier::util::rectCenter(button.geometry());
    dialog.handle(renderer, {.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, area);
    dialog.handle(renderer, {.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, area);
  };
  CHECK(mv->isChecked() && !mz->isChecked() && !copy->isEnabled() && !copy->isChecked() && !row->isVisible());
  CHECK(!ok->isEnabled());
  click(*ok);
  CHECK(!dialog.busy() && !fs::exists(root / "Project2", ec));
  const auto* find = dynamic_cast<const glacier::PushButton*>(dialog.findChild("find"));
  const auto* choose = dynamic_cast<const glacier::PushButton*>(dialog.findChild("choose"));
  CHECK(find && choose);
  click(*find);
  dialog.handle(renderer, {.type = KeyEscape}, area);
  CHECK(dialog.isOpen() && !ok->isEnabled());
  const auto pick = [&](const glacier::Widget& button, const fs::path& folder) {
    click(button);
    dialog.handle(renderer, {.type = KeySelectAll}, area);
    dialog.handle(renderer, {.type = TextInput, .text = folder.generic_string()}, area);
    dialog.handle(renderer, {.type = KeyEnter}, area);
  };
  pick(*find, root / "MV");
  CHECK(dialog.isOpen() && ok->isEnabled() && copy->isChecked());
  click(*choose);
  dialog.handle(renderer, {.type = KeyEscape}, area);
  CHECK(dialog.isOpen() && location->text() == root.generic_string());
  pick(*choose, root / "MZ");
  CHECK(location->text() == (root / "MZ").generic_string() && name->text() == "Project1" && title->text() == "Project1");
  click(*cancel);
  CHECK(!dialog.isOpen() && dialog.selectedPath().empty());
  settings.setValue("allow_missing_engines", true);
  CHECK(dialog.open(settings, &none) && !ok->isEnabled());
  glacier::Application::setDeveloperMode(true);
  dialog.poll();
  CHECK(ok->isEnabled() && !copy->isEnabled());
  glacier::Application::setDeveloperMode(false);
  click(*ok);
  CHECK(!ok->isEnabled() && !dialog.busy());
  dialog.reject();
  settings.remove("allow_missing_engines");
  glacier::Application::setDeveloperMode(true);
  CHECK(dialog.open(settings, &none) && !ok->isEnabled());
  dialog.reject();
  CHECK(dialog.open(settings, &none, true) && ok->isEnabled());
  name->setText("Developer example");
  click(*ok);
  CHECK(waitForCreation(dialog) && dialog.selectedPath() == root / "Developer example/Game.rpgproject");
  CHECK(!fs::exists(root / "Developer example/index.html", ec));
  glacier::Application::setDeveloperMode(false);

  settings.setValue("rpgMakerMVLocation", (root / "MV").generic_string());
  const auto before = settings.serialize();
  CHECK(dialog.open(settings, &none));
  dialog.layout(area);
  CHECK(name->text() == "Project2" && name->selectedText() == name->text() && title->text() == name->text());
  CHECK(name->geometry().width > 0 && name->geometry().right() <= title->geometry().x && name->geometry().bottom() <= location->geometry().y);
  dialog.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  dialog.handle(renderer, {.type = MouseMove}, area);
  CHECK(title->geometry().right() <= name->geometry().x);
  name->setText("旅路");
  CHECK(title->text() == "旅路");
  title->setText("My game");
  name->setText("../here");
  CHECK(!ok->isEnabled());
  name->setText("Project1");
  CHECK(title->text() == "My game" && ok->isEnabled());
  click(*ok);
  CHECK(dialog.isOpen() && !dialog.busy() && fs::is_empty(root / "Project1", ec));
  location->setText((root / "missing").generic_string());
  click(*ok);
  CHECK(!dialog.busy() && !fs::exists(root / "missing", ec));
  click(*extensions);
  CHECK(extensions->isChecked());
  dialog.handle(renderer, {.type = KeyEscape}, area);
  dialog.remember(settings);
  CHECK(!dialog.isOpen() && dialog.selectedPath().empty() && settings.serialize() == before);

  int accepted = 0;
  dialog.accepted.connect([&] {
    ++accepted;
  });
  CHECK(dialog.open(settings, &none));
  dialog.layout(area);
  CHECK(copy->isEnabled() && copy->isChecked());
  fs::rename(root / "MV/NewData", root / "MV/Offline", ec);
  CHECK(!ec);
  click(*ok);
  CHECK(!dialog.busy() && dialog.isOpen() && !copy->isEnabled() && !copy->isChecked());
  CHECK(!fs::exists(root / "Project2", ec));
  fs::rename(root / "MV/Offline", root / "MV/NewData", ec);
  CHECK(!ec);
  pick(*find, root / "MV");
  CHECK(copy->isEnabled() && copy->isChecked());
  click(*copy);
  CHECK(!copy->isChecked() && ok->isEnabled() && !extensions->isChecked());
  click(*extensions);
  CHECK(extensions->isChecked());
  const auto center = glacier::util::rectCenter(ok->geometry());
  dialog.handle(renderer, {.type = MouseDown, .x = center.x, .y = center.y, .button = 1}, area);
  dialog.handle(renderer, {.type = MouseMove, .x = 1, .y = 1}, area);
  dialog.handle(renderer, {.type = MouseUp, .x = 1, .y = 1, .button = 1}, area);
  CHECK(dialog.isOpen() && !dialog.busy());
  click(*ok);
  CHECK(dialog.busy() && !mv->isEnabled() && !extensions->isEnabled() && !ok->isEnabled() && cancel->isEnabled());
  CHECK(waitForCreation(dialog) && !dialog.isOpen() && accepted == 1 && dialog.selectedPath() == root / "Project2/Game.rpgproject");
  editor::Project project;
  CHECK(!project.read(dialog.selectedPath()).hasErrors() && !project.isMZ() && project.title == "Project2");

  CHECK(project.extensionsEnabled && fs::is_directory(root / "Project2/oreconfig", ec));
  CHECK(!fs::exists(root / "Project2/index.html", ec));
  dialog.remember(settings);
  CHECK(!settings.contains("projectExtensions"));
  settings.remove("rpgMakerMVLocation");
  settings.setValue("rpgMakerMZLocation", (root / "MZ").generic_string());
  settings.setValue("rpgMakerMZVersion", "0");
  settings.setValue("projectExtensions", "1");
  settings.setValue("locale", "ja-JP.UTF-8");
  CHECK(dialog.open(settings, &none));
  dialog.layout(area);
  CHECK(mz->isChecked() && !mv->isChecked() && copy->isEnabled() && copy->isChecked());
  CHECK(row->isVisible() && initial->items().size() == 4 && initial->currentIndex() == 0);
  CHECK(extensions->isChecked() && copy->geometry().bottom() <= extensions->geometry().y && extensions->geometry().bottom() <= row->geometry().y);
  CHECK(row->geometry().height > 0 && row->geometry().bottom() <= ok->geometry().y);
  initial->setCurrentIndex(1);
  click(*mv);
  CHECK(!copy->isChecked() && !row->isVisible() && !ok->isEnabled());
  click(*mz);
  CHECK(copy->isChecked() && row->isVisible() && initial->currentIndex() == 1);
  click(*copy);
  CHECK(!row->isVisible());
  click(*copy);
  CHECK(row->isVisible() && initial->currentIndex() == 1);
  location->setText((root / "MZ").generic_string());
  name->setText("Tutorial copy");
  title->setText("ようこそ");
  const auto tutorial = root / "MZ/newdata-1";
  const auto offline = root / "MZ/Offline";
  fs::rename(tutorial, offline, ec);
  CHECK(!ec);
  click(*ok);
  CHECK(!dialog.busy() && dialog.isOpen() && initial->items().size() == 3 && initial->currentIndex() == 0);
  CHECK(!fs::exists(root / "MZ/Tutorial copy", ec));
  fs::rename(offline, tutorial, ec);
  CHECK(!ec);
  pick(*find, root / "MZ");
  CHECK(initial->items().size() == 4 && title->text() == "ようこそ");
  initial->setCurrentIndex(1);
  click(*ok);
  CHECK(waitForCreation(dialog) && !dialog.isOpen() && accepted == 2);
  const auto output = root / "MZ/Tutorial copy";
  CHECK(dialog.selectedPath() == output / "Game.rmmzproject");
  const auto version = ProjectFiles::readVersion(dialog.selectedPath());
  CHECK(version && version->version == "RPGMZ 1.0.0");
  CHECK(!project.read(dialog.selectedPath()).hasErrors() && project.isMZ() && project.title == "ようこそ" && project.extensionsEnabled);
  CHECK(read(output / "data/Items.json").at(1).at("name") == "薬草");
  dialog.remember(settings);
  CHECK(settings.value("projectBaseDirectory") == (root / "MZ").generic_string());

  settings.setValue("rpgMakerMVLocation", (root / "MV").generic_string());
  CHECK(dialog.open(settings, &none));
  dialog.layout(area);
  CHECK(mv->isChecked() && copy->isChecked() && !row->isVisible());
  name->setText("Cancelled");
  click(*ok);
  CHECK(dialog.busy());
  click(*cancel);
  CHECK(waitForCreation(dialog) && !dialog.isOpen());
  // If the worker won the race it must report a complete, readable project.
  if (dialog.selectedPath().empty()) {
    CHECK(accepted == 2 && !fs::exists(root / "MZ/Cancelled", ec));
  } else {
    CHECK(accepted == 3 && !project.read(dialog.selectedPath()).hasErrors() && project.title == "Cancelled");
  }

  settings.remove("rpgMakerMVLocation");
  CHECK(dialog.open(settings, &none));
  dialog.layout(area);
  CHECK(mz->isChecked() && copy->isChecked() && extensions->isChecked());
  click(*extensions);
  CHECK(!extensions->isChecked());
  click(*mv);
  click(*mz);
  CHECK(!extensions->isChecked() && copy->isChecked());
  name->setText("Stock project");
  click(*ok);
  CHECK(waitForCreation(dialog) && !dialog.isOpen());
  const auto stock = root / "MZ/Stock project";
  CHECK(dialog.selectedPath() == stock / "Game.rmmzproject");
  CHECK(!project.read(dialog.selectedPath()).hasErrors() && project.isMZ() && !project.extensionsEnabled);
  CHECK(!fs::exists(stock / "oreconfig", ec) && !fs::exists(stock / ".ore", ec));
  dialog.remember(settings);
  glacier::Settings reopened;
  CHECK(reopened.deserialize(settings.serialize()));
  CHECK(reopened.value("projectExtensions") == "1");
  CHECK(!editor::startup::autoEnableExtensions(reopened, stock / "."));
  CHECK(editor::startup::autoEnableExtensions(reopened, root / "MV"));
  // A malformed preference group must not turn a stock project into an extended one.
  CHECK(reopened.setValue("projectExtensionOptOut", false));
  dialog.remember(reopened);
  CHECK(!editor::startup::autoEnableExtensions(reopened, stock));
  CHECK(editor::startup::autoEnableExtensions(reopened, root / "MV"));

  // Creating a stock project with the default off must also record the choice.
  glacier::Settings defaults;
  dialog.remember(defaults);
  CHECK(defaults.setValue("projectExtensions", "1"));
  CHECK(!editor::startup::autoEnableExtensions(defaults, stock));
  CHECK(editor::startup::autoEnableExtensions(defaults, root / "MV"));

  CHECK(editor::enableProjectExtensions(stock));
  editor::startup::rememberExtensions(reopened, stock, true);
  CHECK(editor::startup::autoEnableExtensions(reopened, stock));
  CHECK(!project.read(dialog.selectedPath()).hasErrors() && project.extensionsEnabled);
  return true;
}

bool checkProject() {
  constexpr std::array capture{"OpenRPGEditor", "--new-project", "--snapshot", "form.ppm"};
  constexpr std::array benchmark{"OpenRPGEditor", "--profile", "--width", "1920", "--height=1080", "--zoom", "25", "Game.rpgproject"};
  editor::EditorCommandLine profile;
  CHECK(profile.parse(static_cast<int>(benchmark.size()), benchmark.data()));
  CHECK(profile.windowWidth == 1920 && profile.windowHeight == 1080 && profile.zoomPercent == 25);
  for (const auto* option : {"--width=639", "--height=479", "--width=8193", "--height=8193", "--zoom=0", "--zoom=26", "--zoom=425", "--zoom=25%"}) {
    const std::array invalid{"OpenRPGEditor", option};
    CHECK(!editor::EditorCommandLine{}.parse(static_cast<int>(invalid.size()), invalid.data()));
  }

  constexpr std::array otherView{"OpenRPGEditor", "--new-project", "--file-dialog"};
  editor::EditorCommandLine command;
  CHECK(command.parse(static_cast<int>(capture.size()), capture.data()) && command.args.has("--new-project") && command.args.positional().empty());
  CHECK(command.windowWidth == 1440 && command.windowHeight == 900 && command.zoomPercent == 0);
  CHECK(!editor::EditorCommandLine{}.parse(static_cast<int>(otherView.size()), otherView.data()));
  constexpr std::array developer{"OpenRPGEditor", "--developer-mode", "--new-project"};
  constexpr std::array allow{"OpenRPGEditor", "--allow-missing-engines", "--first-boot=4"};
  CHECK(editor::EditorCommandLine{}.parse(static_cast<int>(developer.size()), developer.data()));
  CHECK(editor::EditorCommandLine{}.parse(static_cast<int>(allow.size()), allow.data()));
  const glacier::Settings empty;
  editor::initializeDeveloperMode(empty, true, false);
  CHECK(glacier::Application::developerMode() && !editor::allowMissingEngines(empty));
  editor::initializeDeveloperMode(empty, false, true);
  CHECK(glacier::Application::developerMode() && editor::allowMissingEngines(empty, true));
  editor::initializeDeveloperMode(empty, false, false);
  CHECK(!glacier::Application::developerMode() && !editor::allowMissingEngines(empty, true));
  CHECK(!empty.isDirty());

  for (const auto* name : {"", ".", "..", "dir/file", "dir\\file", "con", "NUL.txt", "Lpt2", "Trailing.", "A ", "a:b", "a\nb"}) {
    CHECK(!ProjectFiles::validFolderName(name));
  }

  CHECK(ProjectFiles::validFolderName("Eden 2") && ProjectFiles::validFolderName("旅路"));
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec);
  CHECK(!ec);
  const auto root = temp / std::format("ore-create-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(fs::create_directory(root, ec));
  const Fixture fixture{root};
  CHECK(fs::create_directory(root / "MV", ec) && fs::create_directory(root / "MZ", ec));
  CHECK(starter(root / "MV", false));
  CHECK(starter(root / "MZ", true));
  CHECK(variants(root / "MZ"));
  CHECK(dialogChecks(root));
  return true;
}
} // namespace

int main() {
  return checkProject() ? 0 : 1;
}
