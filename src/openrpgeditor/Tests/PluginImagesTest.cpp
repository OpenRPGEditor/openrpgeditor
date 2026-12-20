#include "Editor/Scripting/Plugins/PluginImages.hpp"
#include "Editor/Scripting/Plugins/PluginFiles.hpp"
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
using namespace ore::script;
bool writePng(const fs::path& path, unsigned width, unsigned height) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = width;
  image.height = height;
  image.format = PNG_FORMAT_RGBA;
  std::vector<uint8_t> pixels(PNG_IMAGE_SIZE(image), 128);
  png_alloc_size_t count{};
  if (!png_image_write_to_memory(&image, nullptr, &count, 0, pixels.data(), 0, nullptr))
    return false;
  std::vector<uint8_t> bytes(count);
  if (!png_image_write_to_memory(&image, bytes.data(), &count, 0, pixels.data(), 0, nullptr))
    return false;
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(count));
  return file.good();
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
  PluginUi panel;
  std::string bytecode;
  if (!panel.compileScript(script, "translations.as", bytecode) || bytecode.empty())
    return 24;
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
      panel.view().value("fallback") != "Grundlage")
    return 25;
  if (panel.view().value("formatted") != "{B} = A" || panel.view().value("broken") != "Hello World" || panel.view().value("triple") != "1 2 3")
    return 26;
  std::ofstream(plugin / "coordinates.as") << R"(
#ifdef ORE_EDITOR
string coordinates() {
  const int[] point = {12, -4};
  return format("X {}, Y {}", point[0], point[1]);
}
#endif
)";
  PluginUi included;
  if (!included.loadScript(R"(#include "coordinates.as"
void buildUi() { ui::label("position", coordinates()); })",
                           {}, plugin) ||
      included.view().value("position") != "X 12, Y -4")
    return 71;

  PluginUi independent;
  if (!independent.loadScript(R"(void buildUi(){ui::label("text",tr("Ready"));})") || independent.view().value("text") != "Ready" || glacier::tr("Ready") != "Ready")
    return 27;
  host.setLocale("de_CH");
  if (panel.view().value("title") != "Bereit")
    return 28;
  // An already loaded plugin and its command editor keep the same snapshot.
  std::ofstream(plugin / "translations.json") << R"({"de":"../outside.json"})";
  PluginUi child;
  auto command = nlohmann::ordered_json::parse(R"({"code":356,"parameters":["Art"]})", nullptr, false);
  if (!panel.openCommandEditor(command, child) || child.view().value("title") != "Bereit")
    return 29;
  host.setLocale("fr");
  if (child.view().value("title") != "Pret" || !child.applyCommandEditor(command) || command["parameters"][0] != "Art Pret")
    return 30;
  host.setPseudoTranslationEnabled(true);
  if (panel.view().value("title") != "Pret" || panel.view().value("ordinary") != glacier::tr("Other") || glacier::tr("Other") == "Other")
    return 31;
  host.setPseudoTranslationEnabled(false);
  host.setLocale("de");
  if (!panel.loadScript(R"(void buildUi(){ui::label("text",tr("Ready"));})", {}, plugin) || panel.view().value("text") != "Ready")
    return 32;
  std::ofstream(plugin / "alternative.json") << R"({"de":{"Ready":"Bestätigt"}})";
  if (!panel.loadScript(R"(void buildUi(){if(ui::loadTranslations("alternative.json"))ui::label("text",tr("Ready"));})", {}, plugin) || panel.view().value("text") != "Bestätigt")
    return 33;
  return 0;
}

int exercise(const fs::path& plugin, const fs::path& project) {
  std::error_code ec;
  fs::create_directories(plugin / "art", ec);
  if (ec || !writePng(plugin / "art" / "icon.PNG", 16, 11) || !writePng(plugin / "wide.png", 4097, 1) || !writePng(plugin / "many.png", 2049, 2048))
    return 1;
  glacier::DiagnosticBag diagnostics([](const auto&) {});
  auto image = PluginImages::load(plugin, "art/icon.PNG", diagnostics);
  if (image.isNull() || image.width() != 16 || image.height() != 11 || diagnostics.hasErrors())
    return 2;
  glacier::PushButton button("Test");
  button.setIcon(image);
  if (button.icon() != image)
    return 3;
  std::ofstream(plugin / "invalid.png") << R"(<svg><image href="file:///outside"/></svg>)";
  std::ofstream(plugin / ".settings", std::ios::binary).write("a\0b", 3);
  std::ofstream(plugin / "empty");
  std::ofstream(plugin / "large.png", std::ios::binary).seekp(8 * 1024 * 1024).put('x');
  for (auto name : {"invalid.png", "wide.png", "many.png", "large.png", "missing.png", "art/icon.svg", "art/../art/icon.PNG", "art//icon.PNG", "C:/icon.png", "art/icon.PNG:stream",
                    "file:///art/icon.PNG", ":/assets/icon.png", "art\\icon.PNG"}) {
    diagnostics.clear();
    if (!PluginImages::load(plugin, name, diagnostics).isNull() || !diagnostics.hasErrors())
      return 4;
  }
  std::string data;
  if (!PluginFiles::read(plugin, ".settings", data, diagnostics, 3) || data != std::string("a\0b", 3))
    return 5;
  if (PluginFiles::read(plugin, ".settings", data, diagnostics, 2) || !data.empty() || !PluginFiles::read(plugin, "empty", data, diagnostics, 0) || !data.empty())
    return 6;
  if (PluginFiles::read({}, "empty", data, diagnostics) || PluginFiles::read(plugin / "art", "icon.PNG", data, diagnostics) ||
      PluginFiles::read(plugin, std::string("empty\0.png", 10), data, diagnostics))
    return 7;
  fs::create_directories(project / "data", ec);
  std::ofstream(project / "data" / "Map001.json") << "map";
  if (!PluginFiles::readProject(project, "data/Map001.json", data, diagnostics) || data != "map" || PluginFiles::read(project, "data/Map001.json", data, diagnostics))
    return 8;
  if (PluginFiles::readProject({}, "empty", data, diagnostics) || PluginFiles::readProject(project, "data/../../empty", data, diagnostics) ||
      PluginFiles::readProject(project, (plugin / "empty").string(), data, diagnostics))
    return 9;
  fs::create_directory_symlink(project, plugin / "escape", ec);
  if (!ec && PluginFiles::read(plugin, "escape/data/Map001.json", data, diagnostics))
    return 10;
  fs::create_symlink(plugin / "art" / "icon.PNG", project / "icon.png", ec);
  if (!ec && PluginFiles::readProject(project, "icon.png", data, diagnostics))
    return 11;
  fs::create_hard_link(project / "data" / "Map001.json", plugin / "external", ec);
  if (!ec && PluginFiles::read(plugin, "external", data, diagnostics))
    return 12;
  fs::remove(plugin / "external", ec);
#ifndef _WIN32
  if (::mkfifo((plugin / "pipe").c_str(), 0600) || PluginFiles::read(plugin, "pipe", data, diagnostics))
    return 13;
#endif
  fs::create_directories(plugin / "src", ec);
  const auto main = plugin / "src" / "main.as";
  std::ofstream(main) << "";
  if (PluginUi::directoryForScript(main) != plugin)
    return 17;
  PluginUi panel;
  auto active = project;
  panel.setProjectRootProvider([&active] { return active; });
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
  if (!panel.loadScript(script, {}, plugin) || panel.view().value("test") != "map")
    return 18;
  const auto hasIcon = [](PluginUi& ui) {
    auto* button = dynamic_cast<glacier::PushButton*>(ui.view().widget("art"));
    return button && button->icon().width() == 16;
  };
  if (!hasIcon(panel) || !panel.loadLayout(R"([{"type":"PushButton","id":"art"}])") || !hasIcon(panel))
    return 19;
  auto command = nlohmann::ordered_json::parse(R"({"code":356,"parameters":["Art"]})", nullptr, false);
  PluginUi child;
  if (!panel.openCommandEditor(command, child) || !hasIcon(child))
    return 20;
  active = project / "second";
  fs::create_directories(active / "data", ec);
  std::ofstream(active / "data" / "Map001.json") << "second";
  if (!child.applyCommandEditor(command) || command["parameters"][0] != "Art second")
    return 21;
  active.clear();
  if (child.applyCommandEditor(command))
    return 22;
  if (!panel.loadScript(R"(
    void buildUi(){
      plugin::readFile("../.settings");
      project::readFile("data/Map001.json");
      if(!plugin::lastReadSucceeded() && !project::lastReadSucceeded())
        ui::label("status","Denied");
    }
  )",
                        {}, plugin) ||
      !panel.view().widget("status"))
    return 23;
  return translationsTest(plugin);
}
} // namespace
int main() {
  std::error_code ec;
  const auto name = std::format("ore-plugin-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  const auto root = fs::temp_directory_path(ec) / name;
  if (ec || !fs::create_directory(root, ec))
    return 14;
#ifdef __linux__
  if (setenv("XDG_CONFIG_HOME", root.c_str(), 1) != 0)
    return 15;
#endif
  const auto plugin = glacier::SettingsManager("OpenRPGEditor", "OpenRPGEditor").configDirectory() / "plugins" / name;
  if (!fs::create_directories(plugin, ec))
    return 16;
  const int result = exercise(plugin, root / "project");
  fs::remove_all(plugin, ec);
  fs::remove_all(root, ec);
  return result;
}
