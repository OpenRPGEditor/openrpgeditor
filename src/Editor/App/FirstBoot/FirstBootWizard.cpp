#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif

#include "Database/Versions.hpp"
#include "Editor/App/EngineRequirements.hpp"
#include "Editor/App/SteamResolver.hpp"
#include "Editor/App/Translation.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/WidgetFactory.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/views/TableView.hpp"

#if ORE_COMPILE_LAYOUTS
#include "Editor/App/FirstBoot/FirstBootExtensions.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootInterface.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootMakers.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootProjects.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootWarning.ui.hpp"
#include "Editor/App/FirstBoot/FirstBootWelcome.ui.hpp"
#endif

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <utility>

namespace editor {
namespace {
namespace fs = std::filesystem;

enum class SetupPage : std::uint8_t {
  Warning,
  Welcome,
  Interface,
  Makers,
  Projects,
  Extensions,
};

constexpr std::array TITLES{trNoop("Before you start"),        trNoop("Welcome to OpenRPGEditor"), trNoop("Interface scale"),
                            trNoop("RPG Maker installations"), trNoop("Project folder"),           trNoop("Optional project features")};

struct Engine {
  const char* code;
  std::uint32_t appId;
};

constexpr std::array ENGINES{Engine{.code = "MV", .appId = 363890}, Engine{.code = "MZ", .appId = 1096900}};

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

fs::path homeDirectory() {
#ifdef _WIN32
  const auto* home = _wgetenv(L"USERPROFILE");
#else
  // The editor only reads the process environment. Child processes get their own copy.
  const auto* home = std::getenv("HOME"); // NOLINT(concurrency-mt-unsafe)
#endif

  return home != nullptr ? fs::path(home) : fs::path{};
}

bool loadPage(glacier::JsonLayout& page, size_t index, glacier::DiagnosticBag& diagnostics) {
#if ORE_COMPILE_LAYOUTS
  const std::array forms{&glacier::generated::FIRST_BOOT_WARNING, &glacier::generated::FIRST_BOOT_WELCOME,  &glacier::generated::FIRST_BOOT_INTERFACE,
                         &glacier::generated::FIRST_BOOT_MAKERS,  &glacier::generated::FIRST_BOOT_PROJECTS, &glacier::generated::FIRST_BOOT_EXTENSIONS};
  return page.load(*forms.at(index), diagnostics);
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

bool FirstBootWizard::required(const glacier::Settings& settings, bool allowMissing) {
  const auto ran = settings.value("ranFirstBootWizard");
  if (ran == "1" || ran == "true") {
    return false;
  }

  return !allowMissingEngines(settings, allowMissing) || settings.value("developer/setupWithoutEngines") != "1";
}

bool FirstBootWizard::allowsMissingEngines() const {
  return glacier::Application::developerMode() && m_allowMissing != nullptr && m_allowMissing->isChecked();
}

bool FirstBootWizard::setup() {
  m_forms.at(std::to_underlying(SetupPage::Welcome)).factory().registerType("LicenseView", [](glacier::Widget& parent, const glacier::WidgetFactory::Properties& properties) {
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

  for (size_t index = 0; index < m_forms.size(); ++index) {
    if (!loadPage(m_forms.at(index), index, diagnostics)) {
      return false;
    }

#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(m_forms.at(index), std::array{"FirstBootWarning", "FirstBootWelcome", "FirstBootInterface", "FirstBootMakers", "FirstBootProjects", "FirstBootExtensions"}.at(index));
#endif

    addPage(glacier::tr(TITLES.at(index)), &m_forms.at(index), [this, index] {
      if (static_cast<SetupPage>(index) == SetupPage::Makers) {
        return validateMakers();
      }

      if (static_cast<SetupPage>(index) == SetupPage::Projects) {
        return validateProjects();
      }

      return static_cast<SetupPage>(index) != SetupPage::Extensions || finish();
    });
  }

  m_allowMissing = dynamic_cast<glacier::CheckBox*>(m_forms.at(std::to_underlying(SetupPage::Makers)).widget("allowMissingEngines"));
  if (m_allowMissing == nullptr) {
    return false;
  }

  m_allowMissing->toggled.connect([this](bool) {
    m_transient = false;
    if (!m_forms.at(std::to_underlying(SetupPage::Makers)).value("error").empty()) {
      validateMakers();
    }
  });

  auto* scale = dynamic_cast<glacier::Slider*>(m_forms.at(std::to_underlying(SetupPage::Interface)).widget("scale"));
  auto* reset = dynamic_cast<glacier::PushButton*>(m_forms.at(std::to_underlying(SetupPage::Interface)).widget("reset"));

  if (!scale || !reset) {
    return false;
  }

  scale->valueChanged.connect([this](float value) {
    m_forms.at(std::to_underlying(SetupPage::Interface)).setValue("percent", std::to_string(std::lround(value)) + "%");
  });
  reset->clicked.connect([scale] {
    scale->setValue(100);
  });

  for (size_t index = 0; index < ENGINES.size(); ++index) {
    auto* combo = dynamic_cast<glacier::ComboBox*>(m_forms.at(std::to_underlying(SetupPage::Makers)).widget(std::string("version") + ENGINES.at(index).code));

    if (!combo) {
      return false;
    }

    m_versions.at(index) = combo;
    combo->addItem(glacier::tr("Latest"));
    const std::span<const std::string_view> versions = index == 0 ? std::span<const std::string_view>(KNOWN_RPG_MV_VERSIONS) : std::span<const std::string_view>(KNOWN_RPG_MZ_VERSIONS);

    for (auto version : versions) {
      combo->addItem(std::string(version));
    }
  }

  for (const auto* id : {"MV", "MZ", "projects"}) {
    auto& form = m_forms.at(std::to_underlying(std::string_view(id) == "projects" ? SetupPage::Projects : SetupPage::Makers));
    auto* button = dynamic_cast<glacier::PushButton*>(form.widget(std::string("choose") + id));

    auto* field = dynamic_cast<glacier::LineEdit*>(form.widget(id));
    if (button == nullptr || field == nullptr) {
      return false;
    }

    // Recheck paths on Next so typing never blocks on network folders.
    field->textChanged.connect([&form](std::string_view) {
      form.setValue("error", "");
    });

    button->clicked.connect([this, id] {
      m_folder = id;
    });
  }

  m_picker.accepted.connect([this] {
    m_forms.at(currentIndex()).setValue(m_folder, toText(m_picker.selectedPath()));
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

bool FirstBootWizard::open(int page, bool allowMissing) {
  if (!m_ready || !this->page(page)) {
    return false;
  }

  const auto& settings = m_manager.settings();
  m_allowMissing->setChecked(allowMissing || settings.value("allow_missing_engines") == "1");
  // A launch flag can precheck this box. Only an explicit edit persists.
  m_transient = allowMissing && !allowMissingEngines(settings);

  const int scale = integer(settings, "ui_scale", 50, 200, 100);
  m_forms.at(std::to_underlying(SetupPage::Interface)).setValue("scale", std::to_string(scale));
  m_forms.at(std::to_underlying(SetupPage::Interface)).setValue("percent", std::to_string(scale) + "%");

  std::optional<SteamResolver> steam;

  for (size_t index = 0; index < ENGINES.size(); ++index) {
    const auto& engine = ENGINES.at(index);
    const auto key = std::string("rpgMaker") + engine.code;
    auto path = settings.value(key + "Location");

    if (path.empty()) {
      if (!steam) {
        steam.emplace();
      }

      path = toText(steam->installPath(engine.appId, std::string("RPG Maker ") + engine.code));
    }

    m_forms.at(std::to_underlying(SetupPage::Makers)).setValue(engine.code, path);
    auto* combo = m_versions.at(index);
    combo->setCurrentIndex(integer(settings, key + "Version", -1, int(combo->items().size()) - 2, -1) + 1);
  }

  const auto home = homeDirectory();
  const auto documents = home / "Documents";
  m_forms.at(std::to_underlying(SetupPage::Projects)).setValue("projects", settings.value("projectBaseDirectory", toText(directory(documents) ? documents : home)));
  m_forms.at(std::to_underlying(SetupPage::Extensions)).setValue("projectExtensions", settings.value("projectExtensions") == "1" ? "true" : "false");

  for (const auto index : {std::to_underlying(SetupPage::Makers), std::to_underlying(SetupPage::Projects), std::to_underlying(SetupPage::Extensions)}) {
    m_forms.at(index).setValue("error", "");
  }

  glacier::Wizard::open();
  setCurrentIndex(page);
  return true;
}

bool FirstBootWizard::validateMakers() {
  auto& form = m_forms.at(std::to_underlying(SetupPage::Makers));
  bool supplied = false;

  for (const auto& engine : ENGINES) {
    const auto path = form.value(engine.code);

    if (path.empty()) {
      continue;
    }

    if (!directory(fromText(path))) {
      form.setValue("error", glacier::trFormat("Choose an existing folder for RPG Maker {} or clear its path.", engine.code));
      return false;
    }

    supplied = true;
  }

  const bool valid = supplied || allowsMissingEngines();
  form.setValue("error", valid ? "" : glacier::tr("Choose an existing RPG Maker MV or MZ installation folder."));
  return valid;
}

bool FirstBootWizard::validateProjects() {
  auto& form = m_forms.at(std::to_underlying(SetupPage::Projects));
  const bool valid = directory(fromText(form.value("projects")));
  form.setValue("error", valid ? "" : glacier::tr("Choose an existing project folder."));
  return valid;
}

bool FirstBootWizard::finish() {
  if (!validateMakers()) {
    setCurrentIndex(std::to_underlying(SetupPage::Makers));
    return false;
  }

  if (!validateProjects()) {
    setCurrentIndex(std::to_underlying(SetupPage::Projects));
    return false;
  }

  const auto* scale = dynamic_cast<glacier::Slider*>(m_forms.at(std::to_underlying(SetupPage::Interface)).widget("scale"));
  if (scale == nullptr) {
    return false;
  }

  auto& form = m_forms.at(std::to_underlying(SetupPage::Extensions));
  auto& settings = m_manager.settings();
  const auto previous = settings;
  // A developer setup with no installation does not count as completing
  // the ordinary wizard when developer mode is off.
  const bool installed = !m_forms.at(std::to_underlying(SetupPage::Makers)).value("MV").empty() || !m_forms.at(std::to_underlying(SetupPage::Makers)).value("MZ").empty();
  settings.setValue("ranFirstBootWizard", installed ? "1" : "0");
  if (glacier::Application::developerMode()) {
    settings.setValue("developer/setupWithoutEngines", installed ? "0" : "1");
    if (!m_transient) {
      settings.setValue("allow_missing_engines", allowsMissingEngines());
    }
  }

  settings.setValue("projectBaseDirectory", m_forms.at(std::to_underlying(SetupPage::Projects)).value("projects"));
  settings.setValue("projectExtensions", form.value("projectExtensions") == "true" ? "1" : "0");
  settings.setValue("ui_scale", std::to_string(std::lround(scale->value())));

  for (size_t index = 0; index < ENGINES.size(); ++index) {
    const auto key = std::string("rpgMaker") + ENGINES.at(index).code;
    settings.setValue(key + "Location", m_forms.at(std::to_underlying(SetupPage::Makers)).value(ENGINES.at(index).code));
    settings.setValue(key + "Version", std::to_string(m_versions.at(index)->currentIndex() - 1));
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

  if (currentIndex() == std::to_underlying(SetupPage::Welcome)) {
    auto* view = dynamic_cast<glacier::TableView*>(m_forms.at(std::to_underlying(SetupPage::Welcome)).widget("license"));
    if (view && (view->handleScrollBarEvent(event) || (event.type == MouseWheel && view->handleWheel(event.y, m_cursor)))) {
      return;
    }
  }

  if (currentIndex() == std::to_underlying(SetupPage::Makers)) {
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
    const auto path = fromText(m_forms.at(currentIndex()).value(m_folder));
    m_picker.open({.mode = glacier::FileDialog::Mode::Directory, .title = glacier::tr("Choose a folder"), .directory = directory(path) ? path : homeDirectory()}, &renderer.window());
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
