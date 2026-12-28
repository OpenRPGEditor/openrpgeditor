#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#include "Editor/App/StartupProject.hpp"
#include "Editor/Project/ProjectExtensions.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/SettingsManager.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <system_error>

#define CHECK(expr)                                                                                                                                                                                    \
  if (const auto passed = static_cast<bool>(expr); !passed) {                                                                                                                                          \
    std::cerr << "Check failed at line " << __LINE__ << " (" << #expr << ")\n";                                                                                                                        \
    return 1;                                                                                                                                                                                          \
  }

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
  glacier::Application::setDeveloperMode(false);
  editor::FirstBootWizard wizard(manager);
  CHECK(wizard.open());
  CHECK(wizard.count() == 6);
  constexpr glacier::Rect viewport{.width = 1280, .height = 720};
  wizard.layout(viewport);
  for (int i = 0; i < wizard.count(); ++i) {
    const auto* page = dynamic_cast<glacier::JsonLayout*>(wizard.page(i));
    CHECK(page);
    CHECK(dynamic_cast<glacier::GridLayout*>(page->rootWidget()->layout()));
  }

  const auto* welcome = dynamic_cast<const glacier::JsonLayout*>(wizard.page(1));
  CHECK(welcome != nullptr);
  const auto* license = dynamic_cast<const glacier::MultiLineLabel*>(welcome->widget("license"));
  std::ifstream file(ORE_LICENSE_PATH, std::ios::binary);
  const std::string expected{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  CHECK(license != nullptr && license->isScrollable() && !expected.empty() && license->text() == expected);
  CHECK(!wizard.back());
  CHECK(wizard.next());
  CHECK(wizard.back());
  CHECK(wizard.next());
  CHECK(wizard.next());
  const auto* interface = dynamic_cast<glacier::JsonLayout*>(wizard.page(2));
  CHECK(interface);
  auto* scale = dynamic_cast<glacier::Slider*>(interface->widget("scale"));
  CHECK(scale);
  scale->setValue(175);
  CHECK(interface->value("percent") == "175%");
  wizard.reject();
  CHECK(settings.value("ui_scale").empty());
  CHECK(wizard.open(2));
  CHECK(scale->value() == 100);
  scale->setValue(150);
  CHECK(wizard.next());
  auto* makers = dynamic_cast<glacier::JsonLayout*>(wizard.page(3));
  CHECK(makers);
  auto* allowMissing = dynamic_cast<glacier::CheckBox*>(makers->widget("allowMissingEngines"));
  CHECK(allowMissing && !allowMissing->isVisible() && !wizard.allowsMissingEngines());
  CHECK(makers->setValue("MV", ""));
  CHECK(makers->setValue("MZ", ""));
  CHECK(!wizard.next() && !makers->value("error").empty());
  allowMissing->setChecked(true);
  CHECK(!wizard.next() && !wizard.allowsMissingEngines());
  allowMissing->setChecked(false);
  CHECK(makers->setValue("MZ", temp.string()) && makers->value("error").empty());
  auto* version = dynamic_cast<glacier::ComboBox*>(makers->widget("versionMZ"));
  CHECK(version);
  version->setCurrentIndex(2);
  CHECK(wizard.next());
  auto* projects = dynamic_cast<glacier::JsonLayout*>(wizard.page(4));
  CHECK(projects);
  CHECK(projects->setValue("projects", (temp / "missing").string()));
  CHECK(!wizard.next() && !projects->value("error").empty());
  CHECK(projects->setValue("projects", temp.string()) && projects->value("error").empty());
  CHECK(wizard.next());
  CHECK(wizard.isOpen() && wizard.currentIndex() == 5);
  auto* extensions = dynamic_cast<glacier::JsonLayout*>(wizard.page(5));
  CHECK(extensions);
  CHECK(extensions->value("projectExtensions") == "false");
  CHECK(settings.value("projectExtensions").empty());
  CHECK(extensions->setValue("projectExtensions", "true"));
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
  CHECK(settings.value("projectExtensions") == "1");
  CHECK(wizard.open(4));
  CHECK(wizard.currentIndex() == 4);
  CHECK(scale->value() == 150);
  CHECK(wizard.next());
  CHECK(extensions->value("projectExtensions") == "true");
  CHECK(extensions->setValue("projectExtensions", "false"));
  wizard.reject();
  CHECK(settings.value("projectExtensions") == "1");
  CHECK(wizard.open(5) && extensions->value("projectExtensions") == "true");
  CHECK(extensions->setValue("projectExtensions", "false"));
  CHECK(wizard.next() && settings.value("projectExtensions") == "0");
  wizard.reject();

  // The launch flag prechecks the override for this session. The ordinary
  // setup marker must stay unset when the installation list is empty.
  glacier::Application::setDeveloperMode(true);
  CHECK(wizard.open(3, true));
  wizard.layout(viewport);
  CHECK(allowMissing->isVisible() && allowMissing->isChecked() && wizard.allowsMissingEngines());
  CHECK(makers->setValue("MV", "") && makers->setValue("MZ", (temp / "missing").generic_string()));
  CHECK(!wizard.next());
  CHECK(makers->setValue("MZ", ""));
  CHECK(wizard.next() && wizard.next() && wizard.next() && !wizard.isOpen());
  settings.clear();
  CHECK(manager.load());
  CHECK(!settings.contains("allow_missing_engines") && !settings.contains("developer_mode"));
  CHECK(editor::FirstBootWizard::required(settings) && !editor::FirstBootWizard::required(settings, true));
  CHECK(wizard.open(3) && !allowMissing->isChecked());
  CHECK(makers->setValue("MV", "") && makers->setValue("MZ", ""));
  CHECK(!wizard.next() && !makers->value("error").empty());
  allowMissing->click();
  CHECK(wizard.allowsMissingEngines() && makers->value("error").empty());
  CHECK(makers->setValue("MV", (temp / "missing").generic_string()));
  CHECK(!wizard.next() && !makers->value("error").empty());
  allowMissing->click();
  CHECK(!wizard.allowsMissingEngines() && !makers->value("error").empty());
  allowMissing->click();
  CHECK(wizard.allowsMissingEngines() && !makers->value("error").empty());
  CHECK(makers->setValue("MV", "") && makers->value("error").empty());
  glacier::Application::setDeveloperMode(false);
  CHECK(!allowMissing->isVisible() && !wizard.next());
  glacier::Application::setDeveloperMode(true);
  CHECK(allowMissing->isVisible() && wizard.next() && wizard.next() && wizard.next());
  settings.clear();
  CHECK(manager.load() && settings.value("allow_missing_engines") == "1");
  CHECK(!editor::FirstBootWizard::required(settings));
  glacier::Application::setDeveloperMode(false);
  CHECK(editor::FirstBootWizard::required(settings, true));
  CHECK(wizard.open(3) && !wizard.allowsMissingEngines());
  CHECK(makers->setValue("MV", "") && makers->setValue("MZ", "") && !wizard.next());
  wizard.reject();

  const auto legacy = temp / "config.json";
  const auto marker = temp / "Example.rmmzproject";
  std::ofstream(marker) << "RPGMZ 1.0.0";
  const nlohmann::ordered_json original = {{"ranFirstBootWizard", true}, {"lastProject", marker.generic_string()}, {"uiScale", 1.75}, {"rpgMakerMZVersion", 1}, {"projectBaseDirectory", "legacy"}};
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
  CHECK(nlohmann::ordered_json::parse(std::ifstream(legacy), nullptr, false) == original);
  settings.setValue("lastProject", legacy.generic_string());
  CHECK(editor::startup::lastProject(settings).empty());
  std::ofstream(legacy) << "invalid";
  CHECK(!editor::startup::importLegacy(settings, legacy));
  const auto game = temp / "test-project";
  CHECK(fs::create_directories(game / "data", ec));
  CHECK(fs::create_directory(game / ".ore", ec));
  std::ofstream(game / ".ore/transient.json") << R"({"imguiState":"unchanged"})";
  CHECK(fs::create_directory(game / "editor", ec));
  std::ofstream(game / "editor/config.json") << R"({"mapStateList":[]})";
  std::ofstream(game / "editor/unknown") << "keep";
  const auto project = game / "Game.rpgproject";
  std::ofstream(project) << "RPGMV 1.6.3";
  CHECK(!editor::projectExtensionsEnabled(game));
  CHECK(editor::enableProjectExtensions(game));
  CHECK(editor::projectExtensionsEnabled(project));
  CHECK(editor::enableProjectExtensions(game));
  CHECK(!fs::exists(game / "editor") && fs::exists(game / "oreconfig/unknown"));
  CHECK(fs::file_size(project) == 11);
  CHECK(fs::exists(game / ".ore/transient.json"));
  const auto otherGame = temp / "another-project";
  CHECK(fs::create_directories(otherGame / "data", ec));
  CHECK(fs::create_directory(otherGame / "editor", ec));
  CHECK(editor::hasLegacyProjectSettings(otherGame));
  std::ofstream(otherGame / "oreconfig") << "conflict";
  CHECK(!editor::enableProjectExtensions(otherGame));
  CHECK(fs::remove(otherGame / "oreconfig", ec));
  CHECK(editor::enableProjectExtensions(otherGame));
  CHECK(!editor::hasLegacyProjectSettings(otherGame) && fs::is_empty(otherGame / "oreconfig"));
  CHECK(fs::create_directory(otherGame / "editor", ec));
  std::ofstream(otherGame / "editor/old.json") << "preserve";
  CHECK(editor::enableProjectExtensions(otherGame));
  CHECK(fs::exists(otherGame / "editor/old.json") && fs::is_empty(otherGame / "oreconfig"));
  CHECK(fs::remove_all(temp, ec) > 0 && !ec);
  return 0;
}
