#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/Plugins.hpp"
#include "Editor/Project/ErrorCheckingDialog.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <source_location>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace {
namespace fs = std::filesystem;
namespace render = glacier::render;
namespace util = glacier::util;

void require(bool condition, std::source_location location = std::source_location::current()) {
  if (!condition) {
    std::fprintf(stderr, "ErrorCheckingTest failed at line %u\n", location.line());
    std::exit(EXIT_FAILURE);
  }
}

struct Project {
  fs::path root;

  ~Project() {
    std::error_code error;
    fs::remove_all(root, error);
  }
};

void write(const fs::path& file, std::string_view text) {
  std::ofstream stream(file, std::ios::binary);
  stream << text;
  stream.close();
  require(stream.good());
}

void populate(const fs::path& root) {
  const auto data = root / "data";
  std::error_code error;
  require(fs::create_directory(data, error));
  for (const auto file : rpgm::files::CORE) {
    write(data / file, file == rpgm::files::SYSTEM ? "{}" : "[]");
  }

  write(data / rpgm::files::ACTORS, R"([null,
    {"id":1,"name":"Harold","characterName":"people/hero","faceName":"party/Leader","note":"Keep this"},
    {"id":2,"name":"Therese","characterName":"People/guard","faceName":"Party/Shield"},
    {"id":3,"name":"Marsha","characterName":"people/Mage","faceName":"party/MAGE"},
    {"id":4,"name":"Lucius","characterName":"People/Healer","faceName":"Party/Healer"}
  ])");
  write(data / rpgm::files::ENEMIES, R"([null,{"id":1,"name":"Bat","battlerName":"Caves/bat"}])");
  write(data / rpgm::files::SYSTEM, R"({"boat":{"characterName":"Ship"}})");
  for (const auto* name : {"characters/People/Hero", "characters/People/Guard", "characters/People/Mage", "characters/People/Healer", "faces/Party/Leader", "faces/Party/Mage", "faces/Party/Healer",
                           "enemies/Caves/Bat"}) {
    auto file = root / "img" / name;
    fs::create_directories(file.parent_path(), error);
    require(!error);
    write(file.replace_extension(".png"), "placeholder");
  }

  write(root / "img/characters/Ship.PNG", "placeholder");
  require(fs::create_directories(root / "js/plugins", error));
  write(root / "js/plugins.js", R"(var $plugins = [{"name":"Weather","status":true,"parameters":{}},{"name":"Lighting","status":true,"parameters":{}}];)");
  write(root / "js/plugins/Weather.js", R"JS(fetch("data/clouds.weather");)JS");
  write(root / "js/plugins/Lighting.js", R"JS(fetch("data/map.lights");)JS");
  write(data / "clouds.WEATHER", "asset");
}

void capture(render::Renderer& renderer, const char* variable = "ORE_ERROR_CHECKING_SCREENSHOT") {
  const auto* path = std::getenv(variable);
  if (!path || !*path) {
    return;
  }

  std::uint32_t width{}, height{};
  std::vector<std::uint8_t> pixels;
  require(renderer.window().readPixelsRGBA8(pixels, width, height));
  require(width > 0 && height > 0 && pixels.size() == static_cast<std::size_t>(width) * height * 4);
  std::ofstream image(path, std::ios::binary);
  image << "P6\n" << width << ' ' << height << "\n255\n";
  for (std::size_t index = 0; index < pixels.size(); index += 4) {
    image.write(reinterpret_cast<const char*>(pixels.data() + index), 3);
  }

  image.close();
  require(image.good());
}
} // namespace

int main() {
  using enum render::InputEventType;
  const glacier::Application app("Error checking test");
  constexpr glacier::Rect desktop{.width = 1280, .height = 720};
  render::Renderer renderer({.vsync = false, .initialWidth = 1280, .initialHeight = 720});
  auto theme = glacier::Theme::glacier();
  theme.metrics.transitionMs = 0;

  std::error_code error;
  const auto root = fs::temp_directory_path(error) / std::format("ore-check-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  require(!error && fs::create_directory(root, error));
  const Project project{.root = root};
  populate(root);
  const auto actors = root / "data" / rpgm::files::ACTORS;
  const auto documents = std::make_shared<rpgm::DatabaseDocuments>(root / "data");
  editor::ErrorCheckingDialog dialog;
  auto plugins = Plugins::load(root / "js/plugins.js");
  require(plugins.valid() && plugins.plugins.size() == 2);
  dialog.check().setProject(documents, false, {}, plugins.plugins);
  // Simulate a project changed on disk after the editor took its snapshot.
  plugins.plugins.clear();
  write(root / "js/plugins.js", "var $plugins = [];");

  dialog.check().addEditorExtension("Terrain Editor", ".terrain");
  dialog.check().rescan();
  require(dialog.open());

  const auto wait = [&] {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    dialog.poll();
    while (dialog.check().busy() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      dialog.poll();
    }

    require(!dialog.check().busy());
    dialog.layout(desktop);
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  const auto send = [&](const render::InputEvent& event) {
    dialog.handle(renderer, event, desktop);
    dialog.layout(desktop);
  };

  const auto click = [&](glacier::Rect box) {
    const auto point = util::rectCenter(box);
    require(box.width > 0 && box.height > 0 && dialog.contentsRect().contains(point));
    send({.type = MouseMove, .x = point.x, .y = point.y});
    send({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true});
    send({.type = MouseUp, .x = point.x, .y = point.y, .button = 1});
  };

  wait();
  auto* form = dynamic_cast<glacier::JsonLayout*>(dialog.children().back().get());
  require(form != nullptr);
  const auto control = [&](std::string_view id) {
    auto* widget = form->widget(id);
    require(widget != nullptr);
    return widget;
  };

  const auto hit = [&](std::string_view id) {
    click(control(id)->geometry());
  };
  const auto* tabs = dynamic_cast<glacier::TabWidget*>(control("tabs"));
  auto* results = dynamic_cast<glacier::TableView*>(control("issues"));
  const auto* replacement = dynamic_cast<glacier::LineEdit*>(control("replacement"));
  require(tabs != nullptr && results != nullptr && replacement != nullptr && tabs->currentIndex() == 0);
  const auto abandon = [&](std::string_view id) {
    const auto point = util::rectCenter(control(id)->geometry());
    send({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true});
    send({.type = MouseMove, .x = 1, .y = 1, .leftButtonHeld = true});
    send({.type = MouseUp, .x = 1, .y = 1, .button = 1});
  };
  abandon("showFilenames");
  require(tabs->currentIndex() == 0);
  hit("showFilenames");
  wait();
  require(tabs->currentIndex() == 1 && results->rowCount() >= 3);
  const auto findRow = [&](std::string_view name) {
    for (int row = 0; row < results->rowCount(); ++row) {
      if (results->cellText(row, 2) == name) {
        return row;
      }
    }

    return -1;
  };

  const int hero = findRow("people/hero");
  const int blocked = findRow("img/characters/Ship.PNG");
  const int count = results->rowCount();
  require(hero >= 0 && blocked >= 0 && findRow("Party/Shield") >= 0 && findRow("People/Healer") == -1);
  click(results->rowRect(0));
  require(!control("previous")->isEnabled());
  hit("next");
  require(results->selectedRow() == 1);
  hit("previous");
  require(results->selectedRow() == 0);
  click(results->rowRect(blocked));
  require(!replacement->isEnabled() && replacement->text() == "img/characters/Ship.png" && control("apply")->isEnabled());
  click(results->rowRect(hero));
  require(replacement->isEnabled() && replacement->text() == "People/Hero" && control("apply")->isEnabled());
  wait();
  capture(renderer);

  abandon("apply");
  require(results->rowCount() == count && !dialog.check().changed());
  click(results->rowRect(findRow("People/guard")));
  hit("replacement");
  send({.type = KeySelectAll});
  send({.type = TextInput, .text = "People/Healer"});
  const auto renameAsset = [&](const fs::path& from, const fs::path& to) {
    const auto staging = root / "case-change";
    fs::rename(root / from, staging, error);
    require(!error);
    fs::rename(staging, root / to, error);
    require(!error);
  };

  const int previous = results->selectedRow();
  renameAsset("img/faces/Party", "img/faces/party");
  hit("rescan");
  wait();
  require(results->selectedRow() != previous);
  require(results->selectedRow() == findRow("People/guard") && replacement->text() == "People/Healer");
  capture(renderer, "ORE_DRAFT_SCREENSHOT");
  click(tabs->tabRect(2));
  hit("scanPlugins");
  wait();
  click(tabs->tabRect(1));
  require(replacement->text() == "People/Healer");
  renameAsset("img/faces/party", "img/faces/Party");
  renameAsset("img/characters/People/Guard.png", "img/characters/People/guard.png");
  hit("rescan");
  wait();
  require(findRow("People/guard") == -1 && replacement->text() != "People/Healer");
  renameAsset("img/characters/People/guard.png", "img/characters/People/Guard.png");
  hit("rescan");
  wait();
  require(results->rowCount() == count && findRow("People/guard") >= 0);
  click(results->rowRect(hero));
  hit("replacement");
  send({.type = KeySelectAll});
  send({.type = KeyBackspace});
  require(replacement->text().empty() && !control("apply")->isEnabled());
  send({.type = KeyTab, .control = true});
  require(tabs->currentIndex() == 2);
  send({.type = KeyTab, .control = true});
  require(tabs->currentIndex() == 0);
  send({.type = KeyTab, .shift = true, .control = true});
  require(tabs->currentIndex() == 2);
  send({.type = KeyTab, .shift = true, .control = true});
  require(tabs->currentIndex() == 1 && replacement->text().empty());
  hit("replacement");
  send({.type = TextInput, .text = "People/Hero"});
  require(control("apply")->isEnabled());
  hit("apply");
  wait();
  hit("rescan");
  wait();
  require(results->rowCount() == count - 1 && findRow("people/hero") == -1 && findRow("Party/Shield") >= 0);
  const auto stored = rpgm::DatabaseDocuments::read(actors);
  require(stored && stored->value().at(1).at("characterName") == "People/Hero");
  require(stored->value().at(1).at("note") == "Keep this" && stored->value().at(2).at("characterName") == "People/guard");
  require(documents->value(actors) == stored->value());
  click(results->rowRect(findRow("img/characters/Ship.PNG")));
  hit("apply");
  wait();
  require(fs::is_regular_file(root / "img/characters/Ship.png", error) && !error);
  require(rpgm::DatabaseDocuments::read(root / "data/System.json")->value().at("boat").at("characterName") == "Ship");
  require(!dialog.check().busy() && dialog.check().changed());
  click(tabs->tabRect(2));
  wait();
  require(tabs->currentIndex() == 2);
  hit("scanPlugins");
  wait();
  const auto* candidates = dynamic_cast<glacier::TableView*>(control("candidates"));
  require(candidates != nullptr && candidates->rowCount() == 3 && dialog.check().registered(".terrain"));
  click(candidates->rowRect(0));
  require(!control("toggleRegistration")->isEnabled());
  click(candidates->rowRect(1));
  require(candidates->cellText(1, 1) == ".weather" && !dialog.check().registered(".weather"));
  hit("toggleRegistration");
  wait();
  require(dialog.check().registered(".weather") && findRow("data/clouds.WEATHER") >= 0);
  capture(renderer, "ORE_EXTENSIONS_SCREENSHOT");
  hit("toggleRegistration");
  wait();
  require(!dialog.check().registered(".weather") && findRow("data/clouds.WEATHER") < 0);

  const auto conflict = findRow("People/guard");
  require(conflict >= 0);
  const auto mage = root / "img/faces/Party/Mage.png";
  require(fs::remove(mage, error) && !error);
  require(!dialog.check().applySuggestedReferences(static_cast<std::size_t>(conflict)));
  require(rpgm::DatabaseDocuments::read(actors)->source() == stored->source());
  require(documents->value(actors) == stored->value());
  write(mage, "restored");

  write(actors, "[null]");
  require(!dialog.check().applySuggestedReferences(static_cast<std::size_t>(conflict)));
  require(!dialog.check().apply(static_cast<std::size_t>(conflict), "People/Guard"));
  const auto external = rpgm::DatabaseDocuments::read(actors);
  require(external && external->value().size() == 1);

  click(tabs->tabRect(0));
  require(tabs->currentIndex() == 0);
  abandon("close");
  require(dialog.isOpen());
  hit("close");
  require(!dialog.isOpen() && dialog.open());
  send({.type = KeyEscape});
  require(!dialog.isOpen());

  write(root / "js/plugins.js", R"(var $plugins = [{"name":"Weather","status":true,"parameters":{}}];)");
  dialog.check().setProject(documents, false, {}, plugins.plugins);
  dialog.check().scanPlugins();
  wait();
  require(dialog.check().candidates().empty());
  return 0;
}
