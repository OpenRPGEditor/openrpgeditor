#include "Editor/Scripting/Plugins/PluginImages.hpp"
#include "Editor/Map/PluginBrush.hpp"
#include "Editor/Scripting/Plugins/PluginFiles.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/SettingsManager.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <png.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace {
namespace fs = std::filesystem;

bool writePng(const fs::path& path, unsigned width, unsigned height) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = width;
  image.height = height;
  image.format = PNG_FORMAT_RGBA;
  std::vector<uint8_t> pixels(PNG_IMAGE_SIZE(image), 128);
  png_alloc_size_t count{};
  if (!png_image_write_to_memory(&image, nullptr, &count, 0, pixels.data(), 0, nullptr)) {
    return false;
  }

  std::vector<uint8_t> bytes(count);
  if (!png_image_write_to_memory(&image, bytes.data(), &count, 0, pixels.data(), 0, nullptr)) {
    return false;
  }

  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(count));
  return file.good();
}

int exampleTest(const fs::path& plugin) {
  std::error_code error;
  const auto src = plugin / "src";
  fs::create_directories(src, error);
  for (const auto* file : {"main.as", "snowman.as"}) {
    if (!fs::copy_file(fs::path(ORE_EXAMPLE) / file, src / file, fs::copy_options::overwrite_existing, error)) {
      return 80;
    }
  }

  const auto file = src / "main.as";
  std::ifstream input(file);
  const std::string source(std::istreambuf_iterator<char>{input}, {});
  std::vector<std::string> log;
  {
    ore::script::PluginUi panel;
    panel.setLogger([&](std::string_view text) {
      log.emplace_back(text);
    });

    std::string bytecode;
    if (!panel.compileScript(source, file.string(), bytecode) || bytecode.empty()) {
      return 81;
    }

    if (!panel.loadScript(source, {}, plugin, file) || !panel.source().empty()) {
      return 82;
    }

    const auto icon = panel.actionImage("art/icon.PNG");
    if (icon.isNull() || icon != panel.actionImage("art/icon.PNG") || !panel.actionImage("../art/icon.PNG").isNull()) {
      return 92;
    }

    panel.drawPlugin();
    panel.drawPlugin();
    const auto actions = panel.actions();
    if (actions.size() != 1 || actions.front().checked || !panel.trigger("greet") || !panel.actions().front().checked || !panel.trigger("greet")) {
      return 83;
    }

    if (panel.mapTools().size() != 2) {
      return 84;
    }

    ore::script::PluginMapTools::Stroke stroke;
    stroke.mapWidth = stroke.mapHeight = 50;
    stroke.startX = stroke.startY = 20;
    stroke.x = stroke.y = 22;
    stroke.hasSelection = true;
    ore::script::PluginMapTools::Tool tool;
    if (!panel.describeTool("checkerboard", tool) || tool.undoText != "Draw Checkerboard" || !panel.stroke("checkerboard", ore::script::PluginMapTools::Phase::Begin, stroke) ||
        stroke.preview.size() != 5 || !panel.stroke("checkerboard", ore::script::PluginMapTools::Phase::End, stroke) || stroke.paint.size() != 5) {
      return 85;
    }

    editor::PluginBrush brush;
    brush.select(&panel, tool);
    editor::MapDocument layer;
    layer.reset(32, 32, editor::MapDocument::Layer(1024));
    using enum glacier::render::InputEventType;
    const auto drag = [&] {
      brush.handle({.type = MouseDown, .button = 1}, 0, layer, 100, false);
      glacier::render::InputEvent move{.type = MouseMove};
      move.leftButtonHeld = true;
      brush.handle(move, 66, layer, 100, false);
    };

    drag();
    int preview = 0;
    brush.preview(100, [&](int, int, int value) {
      preview += value == 100;
    });

    brush.cancel();
    if (preview != 5 || layer.isModified() || layer.canUndo()) {
      return 88;
    }

    drag();
    brush.handle({.type = MouseDown, .button = 3}, 66, layer, 100, false);
    if (brush.drawing() || layer.canUndo()) {
      return 94;
    }

    drag();
    brush.handle({.type = MouseUp, .button = 1}, -1, layer, 200, false);
    if (layer.undoText() != "Draw Checkerboard" || std::ranges::count(layer.cells(), 100) != 5) {
      return 89;
    }

    layer.undo();
    if (layer.isModified() || !layer.canRedo()) {
      return 90;
    }

    layer.redo();
    if (layer.cells()[33] != 100 || layer.cells()[1] != 0) {
      return 91;
    }

    if (!panel.stroke("snowman", ore::script::PluginMapTools::Phase::Hover, stroke) || stroke.preview.empty() || !panel.stroke("snowman", ore::script::PluginMapTools::Phase::End, stroke) ||
        stroke.paint.empty() || stroke.erase.empty()) {
      return 86;
    }
  }

  return log == std::vector<std::string>{"Loaded", "Draw", "Hello! (1 so far)", "Hello! (2 so far)", "Unloaded"} ? 0 : 87;
}

int translationsTest(const fs::path& plugin) {
  auto& host = glacier::translations();
  host.setLocale("de-AT.UTF-8");
  const auto script = R"(
    string title=tr("Ready");
    void buildUi(){
      ui::registerMvCommand("Art","form","save");
      ui::label("title",title);
      ui::label("fallback",ui::tr("Base"));
      ui::label("locale",ui::locale());
      ui::label("ordinary",tr("Other"));
      ui::label("formatted",trFormat("{} + {}", "A", "{B}"));
      ui::label("broken",trFormat("Hello {}", "World"));
      ui::label("triple",trFormat("{} {} {}", "1", "2", "3"));
      if(!ui::loadTranslations("../outside.json") && !ui::loadTranslations("bad.json"))
        ui::label("protected",tr("Ready"));
    }
    void onLanguageChanged(){
      ui::setValue("title",tr("Ready"));
      ui::setValue("ordinary",tr("Other"));
    }
    void form(){ ui::label("title",title); }
    bool save(){return ui::setArgument("",tr("Ready"));}
  )";
  ore::script::PluginUi panel;
  std::string bytecode;
  if (!panel.compileScript(script, "translations.as", bytecode) || bytecode.empty()) {
    return 24;
  }

  std::ofstream(plugin / "de.json") << R"({"Base":"Grundlage","Ready":"Bereit"})";
  std::ofstream(plugin / "bad.json") << R"({"de":{"Ready":"partial","error":false}})";
  // A single GNU MO entry, Ready -> Pret. Native byte order is supported.
  const uint32_t header[]{0x950412de, 0, 1, 28, 36, 0, 0, 5, 44, 4, 50};
  std::ofstream(plugin / "fr.mo", std::ios::binary).write(reinterpret_cast<const char*>(header), sizeof(header)).write("Ready\0Pret\0", 11);
  std::ofstream(plugin / "translations.json") << R"({
    "de": "de.json",
    "de_AT": {"Ready":"Fertig","{} + {}":"{1} = {0}","Hello {}":"Bad {9}"},
    "fr": "fr.mo"
  })";
  if (!panel.loadScript(script, {}, plugin) || panel.view().value("title") != "Fertig" || panel.view().value("protected") != "Fertig" || panel.view().value("locale") != "de-AT.UTF-8" ||
      panel.view().value("fallback") != "Grundlage") {
    return 25;
  }

  if (panel.view().value("formatted") != "{B} = A" || panel.view().value("broken") != "Hello World" || panel.view().value("triple") != "1 2 3") {
    return 26;
  }

  std::ofstream(plugin / "coordinates.as") << R"(
#ifdef ORE_EDITOR
string coordinates() {
  const int[] point = {12, -4};
  return format("X {}, Y {}", point[0], point[1]);
}
#endif
)";
  ore::script::PluginUi included;
  if (!included.loadScript(R"(#include "coordinates.as"
void buildUi() { ui::label("position", coordinates()); })",
                           {}, plugin) ||
      included.view().value("position") != "X 12, Y -4") {
    return 71;
  }

  ore::script::PluginUi independent;
  if (!independent.loadScript(R"(void buildUi(){ui::label("text",tr("Ready"));})") || independent.view().value("text") != "Ready" || glacier::tr("Ready") != "Ready") {
    return 27;
  }

  host.setLocale("de_CH");
  if (panel.view().value("title") != "Bereit") {
    return 28;
  }

  // An already loaded plugin and its command editor keep the same snapshot.
  std::ofstream(plugin / "translations.json") << R"({"de":"../outside.json"})";
  ore::script::PluginUi child;
  auto command = nlohmann::ordered_json::parse(R"({"code":356,"parameters":["Art"]})", nullptr, false);
  if (!panel.openCommandEditor(command, child) || child.view().value("title") != "Bereit") {
    return 29;
  }

  host.setLocale("fr");
  if (child.view().value("title") != "Pret" || !child.applyCommandEditor(command) || command["parameters"][0] != "Art Pret") {
    return 30;
  }

  host.setPseudoTranslationEnabled(true);
  if (panel.view().value("title") != "Pret" || panel.view().value("ordinary") != glacier::tr("Other") || glacier::tr("Other") == "Other") {
    return 31;
  }

  host.setPseudoTranslationEnabled(false);
  host.setLocale("de");
  if (!panel.loadScript(R"(void buildUi(){ui::label("text",tr("Ready"));})", {}, plugin) || panel.view().value("text") != "Ready") {
    return 32;
  }

  std::ofstream(plugin / "alternative.json") << R"({"de":{"Ready":"Bestätigt"}})";
  if (!panel.loadScript(R"(void buildUi(){if(ui::loadTranslations("alternative.json"))ui::label("text",tr("Ready"));})", {}, plugin) || panel.view().value("text") != "Bestätigt") {
    return 33;
  }

  return 0;
}

int exercise(const fs::path& plugin, const fs::path& project) {
  std::error_code ec;
  fs::create_directories(plugin / "art", ec);
  if (ec || !writePng(plugin / "art" / "icon.PNG", 16, 11) || !writePng(plugin / "wide.png", 4097, 1) || !writePng(plugin / "many.png", 2049, 2048)) {
    return 1;
  }

  glacier::DiagnosticBag diagnostics([](const auto&) {});
  auto image = ore::script::PluginImages::load(plugin, "art/icon.PNG", diagnostics);
  if (image.isNull() || image.width() != 16 || image.height() != 11 || diagnostics.hasErrors()) {
    return 2;
  }

  glacier::PushButton button("Test");
  button.setIcon(image);
  if (button.icon() != image) {
    return 3;
  }

  std::ofstream(plugin / "invalid.png") << R"(<svg><image href="file:///outside"/></svg>)";
  std::ofstream(plugin / ".settings", std::ios::binary).write("a\0b", 3);
  std::ofstream(plugin / "empty");
  std::ofstream(plugin / "large.png", std::ios::binary).seekp(8 * 1024 * 1024).put('x');
  for (auto name : {"invalid.png", "wide.png", "many.png", "large.png", "missing.png", "art/icon.svg", "art/../art/icon.PNG", "art//icon.PNG", "C:/icon.png", "art/icon.PNG:stream",
                    "file:///art/icon.PNG", ":/assets/icon.png", "art\\icon.PNG"}) {
    diagnostics.clear();
    if (!ore::script::PluginImages::load(plugin, name, diagnostics).isNull() || !diagnostics.hasErrors()) {
      return 4;
    }
  }

  std::string data;
  if (!ore::script::PluginFiles::read(plugin, ".settings", data, diagnostics, 3) || data != std::string("a\0b", 3)) {
    return 5;
  }

  if (ore::script::PluginFiles::read(plugin, ".settings", data, diagnostics, 2) || !data.empty() || !ore::script::PluginFiles::read(plugin, "empty", data, diagnostics, 0) || !data.empty()) {
    return 6;
  }

  if (ore::script::PluginFiles::read({}, "empty", data, diagnostics) || ore::script::PluginFiles::read(plugin / "art", "icon.PNG", data, diagnostics) ||
      ore::script::PluginFiles::read(plugin, std::string("empty\0.png", 10), data, diagnostics)) {
    return 7;
  }

  fs::create_directories(project / "data", ec);
  std::ofstream(project / "data" / "Map001.json") << "map";
  if (!ore::script::PluginFiles::readProject(project, "data/Map001.json", data, diagnostics) || data != "map" || ore::script::PluginFiles::read(project, "data/Map001.json", data, diagnostics)) {
    return 8;
  }

  if (ore::script::PluginFiles::readProject({}, "empty", data, diagnostics) || ore::script::PluginFiles::readProject(project, "data/../../empty", data, diagnostics) ||
      ore::script::PluginFiles::readProject(project, (plugin / "empty").string(), data, diagnostics)) {
    return 9;
  }

  fs::create_directory_symlink(project, plugin / "escape", ec);
  if (!ec && ore::script::PluginFiles::read(plugin, "escape/data/Map001.json", data, diagnostics)) {
    return 10;
  }

  fs::create_symlink(plugin / "art" / "icon.PNG", project / "icon.png", ec);
  if (!ec && ore::script::PluginFiles::readProject(project, "icon.png", data, diagnostics)) {
    return 11;
  }

  fs::create_hard_link(project / "data" / "Map001.json", plugin / "external", ec);
  if (!ec && ore::script::PluginFiles::read(plugin, "external", data, diagnostics)) {
    return 12;
  }

  fs::remove(plugin / "external", ec);
#ifndef _WIN32
  if (::mkfifo((plugin / "pipe").c_str(), 0600) || ore::script::PluginFiles::read(plugin, "pipe", data, diagnostics)) {
    return 13;
  }
#endif
  fs::create_directories(plugin / "src", ec);
  const auto main = plugin / "src" / "main.as";
  std::ofstream(main) << "";
  if (ore::script::PluginUi::directoryForScript(main) != plugin) {
    return 17;
  }

  ore::script::PluginUi panel;
  auto active = project;
  panel.setProjectRootProvider([&active] {
    return active;
  });

  const auto script = R"(
    void buildUi() {
      ui::registerMvCommand("Art", "open", "save");
      ui::imageButton("art","Art","art/icon.PNG");
      string value=plugin::readFile(".settings");
      plugin::readFile("empty");
      if(value.length()==3 && plugin::lastReadSucceeded())
        ui::lineEdit("test",project::readFile("data/Map001.json"));
    }
    void open() {
      ui::button("art","Art");
      ui::setImage("art","art/icon.PNG");
    }
    bool save(){
      string name=project::readFile("data/Map001.json");
      string empty=plugin::readFile("empty");
      return project::lastReadSucceeded() && plugin::lastReadSucceeded() && ui::setArgument("",name);
    }
  )";
  if (!panel.loadScript(script, {}, plugin) || panel.view().value("test") != "map") {
    return 18;
  }

  const auto hasIcon = [](ore::script::PluginUi& ui) {
    auto* button = dynamic_cast<glacier::PushButton*>(ui.view().widget("art"));
    return button && button->icon().width() == 16;
  };

  if (!hasIcon(panel) || !panel.loadLayout(R"([{"type":"PushButton","id":"art"}])") || !hasIcon(panel)) {
    return 19;
  }

  auto command = nlohmann::ordered_json::parse(R"({"code":356,"parameters":["Art"]})", nullptr, false);
  ore::script::PluginUi child;
  if (!panel.openCommandEditor(command, child) || !hasIcon(child)) {
    return 20;
  }

  active = project / "second";
  fs::create_directories(active / "data", ec);
  std::ofstream(active / "data" / "Map001.json") << "second";
  if (!child.applyCommandEditor(command) || command["parameters"][0] != "Art second") {
    return 21;
  }

  active.clear();
  if (child.applyCommandEditor(command)) {
    return 22;
  }

  if (!panel.loadScript(R"(
    void buildUi(){
      plugin::readFile("../.settings");
      project::readFile("data/Map001.json");
      if(!plugin::lastReadSucceeded() && !project::lastReadSucceeded())
        ui::label("status","Denied");
    }
  )",
                        {}, plugin) ||
      !panel.view().widget("status")) {
    return 23;
  }

  return translationsTest(plugin);
}
} // namespace

int main() {
  std::error_code ec;
  const auto name = std::format("ore-plugin-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto root = fs::temp_directory_path(ec) / name;
  if (ec || !fs::create_directory(root, ec)) {
    return 14;
  }
#ifdef __linux__
  if (setenv("XDG_CONFIG_HOME", root.c_str(), 1) != 0 || setenv("XDG_DATA_HOME", root.c_str(), 1) != 0) {
    return 15;
  }
#endif
  const auto plugin = glacier::SettingsManager("OpenRPGEditor", "OpenRPGEditor").configDirectory() / "plugins" / name;
  if (!fs::create_directories(plugin, ec)) {
    return 16;
  }

  int result = exercise(plugin, root / "project");
  if (!result) {
    result = exampleTest(plugin);
  }
#ifdef __linux__
  if (!result) {
    const auto linked = ore::script::PluginPaths::user() / name;
    fs::create_directories(linked.parent_path(), ec);
    fs::create_directory_symlink(plugin, linked, ec);
    if (ec || ore::script::PluginUi::directoryForScript(linked / "src/main.as") != linked) {
      result = 93;
    } else {
      result = exampleTest(linked);
    }
  }
#endif
  fs::remove_all(plugin, ec);
  fs::remove_all(root, ec);
  return result;
}
