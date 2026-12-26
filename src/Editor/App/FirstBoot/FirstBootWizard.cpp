#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"
#include <array>
#endif

#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif

#include "Database/Versions.hpp"
#include "Editor/App/Translation.hpp"
#include "glacier/Glacier.hpp"

#if ORE_COMPILE_LAYOUTS
#include "Editor/App/FirstBoot/FirstBootExtensions.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootInterface.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootMakers.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootProjects.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootWarning.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootWelcome.ui.hpp"
#endif

#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <span>
#include <sstream>

namespace editor {
namespace {
namespace fs = std::filesystem;

enum Page {
  Warning,
  Welcome,
  Interface,
  Makers,
  Projects,
  Extensions
};

constexpr std::array TITLES{trNoop("Before you start"),        trNoop("Welcome to OpenRPGEditor"), trNoop("Interface scale"),
                            trNoop("RPG Maker installations"), trNoop("Project folder"),           trNoop("Optional project features")};
constexpr std::array ENGINES{"MV", "MZ"};

int integer(const glacier::Settings& settings, std::string_view key, int minimum, int maximum, int fallback) {
  const auto value = settings.value(key);
  int result{};
  const auto end = value.data() + value.size();
  const auto parsed = std::from_chars(value.data(), end, result);
  return parsed.ec == std::errc{} && parsed.ptr == end && result >= minimum && result <= maximum ? result : fallback;
}

fs::path fromText(std::string_view name) {
  if (name.empty() || name.find_first_of("\r\n\0", 0, 3) != std::string_view::npos) {
    return {};
  }

  return fs::path(std::u8string(name.begin(), name.end()));
}

std::string toText(const fs::path& path) {
  const auto bytes = path.generic_u8string();
  return {bytes.begin(), bytes.end()};
}

bool directory(const fs::path& path) {
  std::error_code ec;
  return path.is_absolute() && fs::is_directory(path, ec);
}

fs::path environment(const char* name) {
  const auto* value = std::getenv(name);
  return value ? fromText(value) : fs::path{};
}
#ifdef _WIN32
const auto HOME_VARIABLE = "USERPROFILE";
#else
const auto HOME_VARIABLE = "HOME";
#endif

std::vector<fs::path> steamLibraries(const fs::path& home) {
#ifdef _WIN32
  std::vector<fs::path> roots{environment("ProgramFiles(x86)") / "Steam", environment("ProgramFiles") / "Steam"};
#elif defined(__APPLE__)
  std::vector<fs::path> roots{home / "Library/Application Support/Steam"};
#else
  std::vector<fs::path> roots{environment("XDG_DATA_HOME") / "Steam", home / ".local/share/Steam", home / ".steam/steam", home / ".var/app/com.valvesoftware.Steam/data/Steam"};
#endif
  std::vector<fs::path> libraries;
  for (const auto& root : roots) {
    if (!directory(root)) {
      continue;
    }

    libraries.push_back(root);
    std::ifstream file(root / "steamapps/libraryfolders.vdf");
    std::string line;
    while (std::getline(file, line)) {
      std::istringstream fields(line);
      std::string key;
      std::string path;
      if (fields >> std::quoted(key) && key == "path" && fields >> std::quoted(path)) {
        libraries.push_back(fromText(path));
      }
    }

    if (file.eof()) {
      break;
    }
  }

  return libraries;
}

bool loadPage(glacier::JsonLayout& page, size_t index, glacier::DiagnosticBag& diagnostics) {
#if ORE_COMPILE_LAYOUTS
  const std::array forms{
      &glacier::generated::FIRST_BOOT_WARNING, &glacier::generated::FIRST_BOOT_WELCOME,  &glacier::generated::FIRST_BOOT_INTERFACE,
      &glacier::generated::FIRST_BOOT_MAKERS,  &glacier::generated::FIRST_BOOT_PROJECTS, &glacier::generated::FIRST_BOOT_EXTENSIONS,
  };
  return page.load(*forms[index], diagnostics);
#else
  constexpr std::array paths{":/assets/layouts/FirstBootWarning.json", ":/assets/layouts/FirstBootWelcome.json",  ":/assets/layouts/FirstBootInterface.json",
                             ":/assets/layouts/FirstBootMakers.json",  ":/assets/layouts/FirstBootProjects.json", ":/assets/layouts/FirstBootExtensions.json"};
  const auto bytes = glacier::Resource::read(paths.at(index));
  if (!bytes) {
    diagnostics.error("{}", glacier::trFormat("Cannot read {}", paths.at(index)));
    return false;
  }

  return page.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
}
} // namespace

FirstBootWizard::FirstBootWizard(glacier::SettingsManager& manager)
: glacier::Wizard(glacier::tr("OpenRPGEditor setup"), {160, 120, 700, 500})
, m_manager(manager) {
  m_ready = setup();
}

bool FirstBootWizard::required(const glacier::Settings& settings) {
  const auto ran = settings.value("ranFirstBootWizard");
  return ran != "1" && ran != "true";
}

bool FirstBootWizard::setup() {
  m_forms[Welcome].factory().registerType("LicenseView", [](glacier::Widget& parent, const glacier::WidgetFactory::Properties& properties) {
    auto* view = parent.emplaceChild<glacier::TableView>();
    view->setHeaderVisible(false);
    view->setHeaders({""});
    std::istringstream stream(properties.text);
    std::string line;
    while (std::getline(stream, line)) {
      view->addRow({line});
    }

    glacier::WidgetFactory::Control control;
    control.widget = view;
    return control;
  });

  glacier::DiagnosticBag diagnostics;
  for (size_t i = 0; i < m_forms.size(); ++i) {
    if (!loadPage(m_forms[i], i, diagnostics)) {
      return false;
    }
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(m_forms[i], std::array{"FirstBootWarning", "FirstBootWelcome", "FirstBootInterface", "FirstBootMakers", "FirstBootProjects", "FirstBootExtensions"}[i]);
#endif
    addPage(glacier::tr(TITLES[i]), &m_forms[i], [this, i] {
      if (i == Makers) {
        return validateMakers();
      }

      if (i == Projects) {
        return validateProjects();
      }

      return i != Extensions || finish();
    });
  }

  auto* scale = dynamic_cast<glacier::Slider*>(m_forms[Interface].widget("scale"));
  auto* reset = dynamic_cast<glacier::PushButton*>(m_forms[Interface].widget("reset"));
  if (!scale || !reset) {
    return false;
  }

  scale->valueChanged.connect([this](float value) {
    m_forms[Interface].setValue("percent", std::to_string(int(value + 0.5f)) + "%");
  });

  reset->clicked.connect([scale] {
    scale->setValue(100);
  });

  for (size_t i = 0; i < ENGINES.size(); ++i) {
    auto* combo = dynamic_cast<glacier::ComboBox*>(m_forms[Makers].widget(std::string("version") + ENGINES[i]));
    if (!combo) {
      return false;
    }

    m_versions[i] = combo;
    combo->addItem(glacier::tr("Latest"));
    const std::span<const std::string_view> versions = i == 0 ? std::span<const std::string_view>(KNOWN_RPG_MV_VERSIONS) : std::span<const std::string_view>(KNOWN_RPG_MZ_VERSIONS);
    for (auto version : versions) {
      combo->addItem(std::string(version));
    }
  }

  for (const auto* id : {"MV", "MZ", "projects"}) {
    auto& form = m_forms[std::string_view(id) == "projects" ? Projects : Makers];
    auto* button = dynamic_cast<glacier::PushButton*>(form.widget(std::string("choose") + id));
    if (!button || !form.widget(id)) {
      return false;
    }

    button->clicked.connect([this, id] {
      m_folder = id;
    });
  }

  m_picker.accepted.connect([this] {
    m_forms[currentIndex()].setValue(m_folder, toText(m_picker.selectedPath()));
  });

  m_picker.finished.connect([this](glacier::DialogCode) {
    m_folder.clear();
  });

  currentChanged.connect([this](int) {
    for (auto* combo : m_versions) {
      combo->hidePopup();
    }
  });

  return true;
}

bool FirstBootWizard::open(int page) {
  if (!m_ready || !this->page(page)) {
    return false;
  }

  const auto& settings = m_manager.settings();
  const int scale = integer(settings, "ui_scale", 50, 200, 100);
  m_forms[Interface].setValue("scale", std::to_string(scale));
  m_forms[Interface].setValue("percent", std::to_string(scale) + "%");
  const auto home = environment(HOME_VARIABLE);
  const auto libraries = steamLibraries(home);
  for (size_t i = 0; i < ENGINES.size(); ++i) {
    const auto key = std::string("rpgMaker") + ENGINES[i];
    auto path = settings.value(key + "Location");
    if (path.empty()) {
      for (const auto& library : libraries) {
        const auto candidate = library / "steamapps/common" / (std::string("RPG Maker ") + ENGINES[i]);
        if (!directory(candidate)) {
          continue;
        }

        path = toText(candidate);
        break;
      }
    }

    m_forms[Makers].setValue(ENGINES[i], path);
    auto* combo = m_versions[i];
    combo->setCurrentIndex(integer(settings, key + "Version", -1, int(combo->items().size()) - 2, -1) + 1);
  }

  const auto documents = home / "Documents";
  m_forms[Projects].setValue("projects", settings.value("projectBaseDirectory", toText(directory(documents) ? documents : home)));
  m_forms[Extensions].setValue("projectExtensions", settings.value("projectExtensions") == "1" ? "true" : "false");
  for (auto index : {Makers, Projects, Extensions}) {
    m_forms[index].setValue("error", "");
  }

  glacier::Wizard::open();
  setCurrentIndex(page);
  return true;
}

bool FirstBootWizard::validateMakers() {
  auto& form = m_forms[Makers];
  bool supplied = false;
  for (auto engine : ENGINES) {
    const auto path = form.value(engine);
    if (path.empty()) {
      continue;
    }

    if (!directory(fromText(path))) {
      form.setValue("error", glacier::trFormat("Choose an existing folder for RPG Maker {} or clear its path.", engine));
      return false;
    }

    supplied = true;
  }

  form.setValue("error", supplied ? "" : glacier::tr("Choose an existing RPG Maker MV or MZ installation folder."));
  return supplied;
}

bool FirstBootWizard::validateProjects() {
  auto& form = m_forms[Projects];
  const bool valid = directory(fromText(form.value("projects")));
  form.setValue("error", valid ? "" : glacier::tr("Choose an existing project folder."));
  return valid;
}

bool FirstBootWizard::finish() {
  if (!validateMakers()) {
    setCurrentIndex(Makers);
    return false;
  }

  if (!validateProjects()) {
    setCurrentIndex(Projects);
    return false;
  }

  auto& form = m_forms[Extensions];
  auto& settings = m_manager.settings();
  const auto previous = settings;
  settings.setValue("ranFirstBootWizard", "1");
  settings.setValue("projectBaseDirectory", m_forms[Projects].value("projects"));
  settings.setValue("projectExtensions", form.value("projectExtensions") == "true" ? "1" : "0");
  const auto* scale = static_cast<glacier::Slider*>(m_forms[Interface].widget("scale"));
  settings.setValue("ui_scale", std::to_string(int(scale->value() + 0.5f)));
  for (size_t i = 0; i < ENGINES.size(); ++i) {
    const auto key = std::string("rpgMaker") + ENGINES[i];
    settings.setValue(key + "Location", m_forms[Makers].value(ENGINES[i]));
    settings.setValue(key + "Version", std::to_string(m_versions[i]->currentIndex() - 1));
  }

  if (m_manager.save()) {
    return true;
  }

  settings = previous;
  form.setValue("error", glacier::tr("Could not save settings. Check your configuration folder permissions."));
  return false;
}

void FirstBootWizard::poll() {
  if (!isOpen()) {
    return;
  }

  m_picker.poll();
  for (auto* combo : m_versions) {
    combo->pollPopupEvents();
  }
}

void FirstBootWizard::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.handle(event, viewport);
    return;
  }

  using enum glacier::render::InputEventType;
  if (event.type == MouseMove || event.type == MouseDown) {
    m_cursor = {event.x, event.y};
  }

  if (currentIndex() == Welcome) {
    auto* view = static_cast<glacier::TableView*>(m_forms[Welcome].widget("license"));
    if (view && (view->handleScrollBarEvent(event) || (event.type == MouseWheel && view->handleWheel(event.y, m_cursor)))) {
      return;
    }
  }

  if (currentIndex() == Makers) {
    for (auto* combo : m_versions) {
      if (combo->isPopupVisible() && combo->handlePopupEvent(event)) {
        return;
      }

      if ((event.type == MouseDown && event.button == 1 && combo->geometry().contains(m_cursor)) || (combo->isFocused() && (event.type == KeyEnter || event.type == KeySpace))) {
        combo->showPopup(renderer);
        return;
      }
    }
  }

  glacier::Wizard::handle(event, viewport);
  if (!m_folder.empty() && isOpen()) {
    const auto path = fromText(m_forms[currentIndex()].value(m_folder));
    m_picker.open({.mode = glacier::FileDialog::Mode::Directory, .title = glacier::tr("Choose a folder"), .directory = directory(path) ? path : environment(HOME_VARIABLE)}, &renderer.window());
  }
}

void FirstBootWizard::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  glacier::Wizard::render(renderer, theme);
  for (auto* combo : m_versions) {
    if (combo->isPopupVisible()) {
      combo->renderPopup(renderer, theme);
    }
  }

  if (m_picker.isOpen()) {
    m_picker.render(renderer, theme);
  }
}
} // namespace editor
