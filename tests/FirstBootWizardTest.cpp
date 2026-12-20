#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#include "Editor/App/StartupProject.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include <fstream>

#include <chrono>
#include <cstdio>
#include <filesystem>

#define CHECK(expr)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(expr)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "line %d failed %s\n", __LINE__, #expr);                                                                                                                                    \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

int main() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const auto base = fs::temp_directory_path(ec);
  CHECK(!ec);
  const auto temp = base / ("ore-first-boot-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  CHECK(fs::create_directory(temp, ec));
  glacier::SettingsManager manager("interface.json");
  manager.setConfigDirectory(temp);
  auto& settings = manager.settings();
  settings.setValue("unrelated", "preserved");
  CHECK(editor::FirstBootWizard::required(settings));
  editor::FirstBootWizard wizard(manager);
  CHECK(wizard.open());
  CHECK(wizard.count() == 5);
  wizard.layout({0, 0, 1280, 720});
  for (int i = 0; i < 5; ++i) {
    auto* page = dynamic_cast<glacier::JsonLayout*>(wizard.page(i));
    CHECK(page);
    CHECK(dynamic_cast<glacier::GridLayout*>(page->rootWidget()->layout()));
  }
  CHECK(!wizard.back());
  CHECK(wizard.next());
  CHECK(wizard.back());
  CHECK(wizard.next());
  CHECK(wizard.next());
  auto& interface = *static_cast<glacier::JsonLayout*>(wizard.page(2));
  auto* scale = dynamic_cast<glacier::Slider*>(interface.widget("scale"));
  CHECK(scale);
  scale->setValue(175);
  CHECK(interface.value("percent") == "175%");
  wizard.reject();
  CHECK(settings.value("ui_scale").empty());
  CHECK(wizard.open(2));
  CHECK(scale->value() == 100);
  scale->setValue(150);
  CHECK(wizard.next());
  auto& makers = *static_cast<glacier::JsonLayout*>(wizard.page(3));
  CHECK(makers.setValue("MV", ""));
  CHECK(makers.setValue("MZ", ""));
  CHECK(!wizard.next());
  CHECK(makers.setValue("MZ", temp.string()));
  auto* version = dynamic_cast<glacier::ComboBox*>(makers.widget("versionMZ"));
  CHECK(version);
  version->setCurrentIndex(2);
  CHECK(wizard.next());
  auto& projects = *static_cast<glacier::JsonLayout*>(wizard.page(4));
  CHECK(projects.setValue("projects", (temp / "missing").string()));
  CHECK(!wizard.next());
  CHECK(projects.setValue("projects", temp.string()));
  CHECK(wizard.next());
  CHECK(!wizard.isOpen());
  settings.clear();
  CHECK(manager.load());
  CHECK(!editor::FirstBootWizard::required(settings));
  CHECK(settings.value("unrelated") == "preserved");
  CHECK(settings.value("ui_scale") == "150");
  CHECK(settings.value("rpgMakerMVVersion") == "-1");
  CHECK(settings.value("rpgMakerMZVersion") == "1");
  CHECK(settings.value("rpgMakerMZLocation") == temp.string());
  CHECK(settings.value("projectBaseDirectory") == temp.string());
  CHECK(wizard.open(4));
  CHECK(wizard.currentIndex() == 4);
  CHECK(scale->value() == 150);
  wizard.reject();
  const auto legacy = temp / "config.json";
  const auto marker = temp / "Example.rmmzproject";
  std::ofstream(marker) << "RPGMZ 1.0.0";
  const nlohmann::json original = {{"ranFirstBootWizard", true}, {"lastProject", marker.generic_string()}, {"uiScale", 1.75}, {"rpgMakerMZVersion", 1}, {"projectBaseDirectory", "legacy"}};
  std::ofstream(legacy) << original;
  settings.clear();
  settings.setValue("projectBaseDirectory", "");
  CHECK(editor::startup::importLegacy(settings, legacy));
  CHECK(!editor::FirstBootWizard::required(settings));
  CHECK(settings.value("projectBaseDirectory").empty());
  CHECK(settings.value("ui_scale") == "175");
  CHECK(settings.value("rpgMakerMZVersion") == "1");
  CHECK(editor::startup::lastProject(settings) == marker);
  CHECK(!editor::startup::importLegacy(settings, legacy));
  CHECK(!editor::startup::remember(settings, marker));
  CHECK(fs::remove(marker, ec));
  CHECK(editor::startup::lastProject(settings).empty());
  const auto other = temp / "Game.rpgproject";
  std::ofstream(other) << "RPGMV 1.6.2";
  CHECK(editor::startup::remember(settings, other));
  CHECK(editor::startup::lastProject(settings) == other);
  CHECK(!editor::startup::importLegacy(settings, legacy));
  CHECK(editor::startup::lastProject(settings) == other);
  CHECK(nlohmann::json::parse(std::ifstream(legacy), nullptr, false) == original);
  settings.setValue("lastProject", legacy.generic_string());
  CHECK(editor::startup::lastProject(settings).empty());
  std::ofstream(legacy) << "invalid";
  CHECK(!editor::startup::importLegacy(settings, legacy));
  CHECK(fs::remove_all(temp, ec) > 0 && !ec);
  return 0;
}
