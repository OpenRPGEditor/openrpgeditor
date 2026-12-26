#include "Editor/Project/NewProjectDialog.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/StartupProject.hpp"
#include "Editor/App/SteamResolver.hpp"
#include "Editor/Project/NewProjectDialog.ui.hpp"

#include "Database/ProjectFiles.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Settings.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace editor {
namespace fs = std::filesystem;
namespace render = glacier::render;
using glacier::tr;
using glacier::trFormat;
using ProjectFiles::InitialData;

namespace {
constexpr std::array MAKER_KEYS{"rpgMakerMVLocation", "rpgMakerMZLocation"};
constexpr std::array VERSION_KEYS{"rpgMakerMVVersion", "rpgMakerMZVersion"};

constexpr size_t engineIndex(bool mz) {
  return mz ? 1U : 0U;
}

std::string toText(const fs::path& path) {
  const auto bytes = path.generic_u8string();
  return {bytes.begin(), bytes.end()};
}

bool directory(const fs::path& path) {
  std::error_code ec;
  return path.is_absolute() && fs::is_directory(path, ec);
}

bool freeName(const fs::path& path) {
  std::error_code ec;
  return fs::symlink_status(path, ec).type() == fs::file_type::not_found;
}

fs::path defaultLocation() {
#ifdef _WIN32
  const auto* root = _wgetenv(L"USERPROFILE");
#else
  // The editor never mutates its process environment. Copy the path before starting the worker.
  const auto* root = std::getenv("HOME"); // NOLINT(concurrency-mt-unsafe)
#endif

  const auto home = root != nullptr ? fs::path(root) : fs::path{};
  return directory(home / "Documents") ? home / "Documents" : home;
}

fs::path example(const fs::path& maker, bool mz) {
  return maker.is_absolute() ? maker / (mz ? "newdata" : "NewData") : fs::path{};
}

int versionIndex(std::string_view value) {
  int index{};
  const auto parsed = std::from_chars(value.data(), value.data() + value.size(), index);
  return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() ? index : -1;
}

std::string language(std::string locale) {
  locale = locale.substr(0, locale.find_first_of(".@"));
  std::ranges::replace(locale, '-', '_');
  return locale.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string::npos ? locale : std::string{};
}
} // namespace

NewProjectDialog::NewProjectDialog()
: Dialog(tr("New Project"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings fields(*m_form, "NewProjectDialog");
  if (!fields.load<glacier::generated::NEW_PROJECT_DIALOG>()) {
    return;
  }

  fields.bind(m_body, "body");
  fields.bind(m_mv, "mv");
  fields.bind(m_mz, "mz");
  fields.bind(m_find, "find");
  fields.bind(m_name, "name");
  fields.bind(m_title, "title");
  fields.bind(m_location, "location");
  fields.bind(m_choose, "choose");
  fields.bind(m_copy, "copy");
  fields.bind(m_extensions, "projectExtensions");
  fields.bind(m_initialRow, "initialRow");
  fields.bind(m_initial, "initial");
  fields.bind(m_status, "status");
  fields.bind(m_footer, "footer");
  fields.bind(m_buttons.at(0), "ok");
  fields.bind(m_buttons.at(1), "cancel");
  m_ready = fields.valid();
  if (!m_ready) {
    return;
  }

  for (auto* button : {m_mv, m_mz}) {
    button->toggled.connect([this, button](bool checked) {
      if (checked && !m_loading) {
        selectMaker(button == m_mz);
      }
    });
  }

  m_find->clicked.connect([this] {
    m_pick = Picker::Maker;
  });
  m_choose->clicked.connect([this] {
    m_pick = Picker::Location;
  });
  m_picker.accepted.connect([this] {
    picked();
  });
  m_picker.finished.connect([this](glacier::DialogCode) {
    m_pick = Picker::None;
  });
  m_name->textChanged.connect([this](std::string_view text) {
    if (!m_loading) {
      m_autoName = false;
      if (m_autoTitle) {
        m_loading = true;
        m_title->setText(std::string(text));
        m_loading = false;
      }

      validate();
    }
  });

  m_title->textChanged.connect([this](auto) {
    if (!m_loading) {
      m_autoTitle = false;
      validate();
    }
  });

  m_location->textChanged.connect([this](auto) {
    if (!m_loading) {
      validate();
    }
  });

  m_copy->toggled.connect([this](bool copy) {
    if (!m_loading) {
      m_engines.at(engineIndex(m_mz->isChecked())).copy = copy;
      validate();
    }
  });

  m_initial->currentIndexChanged.connect([this](int index) {
    if (!m_loading && index >= 0 && static_cast<size_t>(index) < m_choices.size()) {
      m_choice = m_choices.at(index);
      validate();
    }
  });

  m_buttons.at(0)->clicked.connect([this] {
    submit();
  });
  m_buttons.at(1)->clicked.connect([this] {
    cancel();
  });
  finished.connect([this](glacier::DialogCode) {
    m_initial->hidePopup();
  });
}

bool NewProjectDialog::open(const glacier::Settings& settings, const SteamResolver* steam, bool allowMissing) {
  if (!m_ready || isOpen() || busy()) {
    return false;
  }

  setTitle(tr("New Project"));
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_selected.clear();
  m_pick = Picker::None;
  m_loading = true;
  m_autoName = true;
  m_autoTitle = true;
  m_choice = InitialData::Basic;
  m_locale = language(settings.value("locale", glacier::translations().locale()));
  m_extensions->setChecked(settings.value("projectExtensions") == "1");
  m_allowMissing = allowMissing || settings.value("allow_missing_engines") == "1";
  std::optional<SteamResolver> discovered;
  m_engines = {};
  for (size_t index = 0; index < m_engines.size(); ++index) {
    auto& engine = m_engines.at(index);
    const auto path = settings.value(MAKER_KEYS.at(index));
    engine.version = versionIndex(settings.value(VERSION_KEYS.at(index)));
    engine.maker = startup::path(path);
    if (path.empty()) {
      if (steam == nullptr) {
        discovered.emplace();
        steam = &*discovered;
      }

      engine.maker = index == 0 ? steam->installPath(363890, "RPG Maker MV") : steam->installPath(1096900, "RPG Maker MZ");
    }
  }

  m_location->setText(settings.value("projectBaseDirectory", toText(defaultLocation())));
  suggest();
  const auto rank = [&](bool mz) {
    const auto path = example(m_engines.at(engineIndex(mz)).maker, mz);
    if (ProjectFiles::available(path, mz, InitialData::Basic)) {
      return 2;
    }

    return ProjectFiles::available(path, mz, InitialData::Blank) ? 1 : 0;
  };

  const bool mz = rank(true) > rank(false);
  (mz ? m_mz : m_mv)->setChecked(true);
  m_loading = false;
  selectMaker(mz);
  m_name->setFocused(true);
  m_name->selectAll();
  setOpen(true);
  return true;
}

void NewProjectDialog::suggest() {
  const auto folder = startup::path(m_location->text());
  const bool existing = directory(folder);
  std::string name;
  for (int number = 1; number <= 9999; ++number) {
    name = trFormat("Project{}", number);
    if (!existing || freeName(folder / startup::path(name))) {
      break;
    }
  }

  m_name->setText(name);
  if (m_autoTitle) {
    m_title->setText(std::move(name));
  }
}

void NewProjectDialog::selectMaker(bool mz) {
  m_loading = true;
  const auto& engine = m_engines.at(engineIndex(mz));
  m_example = example(engine.maker, mz);
  m_installed = ProjectFiles::available(m_example, mz, InitialData::Blank);
  const bool available = ProjectFiles::available(m_example, mz, InitialData::Basic);
  m_copy->setEnabled(available);
  m_copy->setChecked(available && engine.copy);
  m_choices.clear();
  std::vector<std::string> items;
  int selected = 0;
  if (mz && available) {
    const auto add = [&](InitialData data, std::string text) {
      if (ProjectFiles::available(m_example, mz, data)) {
        if (m_choice == data) {
          selected = static_cast<int>(items.size());
        }

        items.push_back(std::move(text));
        m_choices.push_back(data);
      }
    };

    add(InitialData::Basic, tr("Basic"));
    add(InitialData::Tutorial, tr("Playable Tutorial"));
    add(InitialData::MapSet, tr("Basic + Map Set"));
    add(InitialData::HdLayout, tr("Basic + HD Layout"));
  }

  m_initial->setItems(std::move(items));
  if (!m_choices.empty()) {
    m_initial->setCurrentIndex(selected);
    m_choice = m_choices.at(selected);
  }

  m_loading = false;
  validate();
}

void NewProjectDialog::picked() {
  const auto path = m_picker.selectedPath();
  if (m_pick == Picker::Location) {
    m_loading = true;
    m_location->setText(toText(path));
    if (m_autoName) {
      suggest();
    }

    m_loading = false;
    validate();
    return;
  }

  const bool mz = m_mz->isChecked();
  if (!ProjectFiles::available(example(path, mz), mz, InitialData::Blank)) {
    m_status->setText(trFormat("Choose an existing RPG Maker {} installation folder.", mz ? "MZ" : "MV"));
    return;
  }

  auto& engine = m_engines.at(engineIndex(mz));
  engine.maker = path;
  engine.chosen = true;
  engine.copy = true;
  selectMaker(mz);
}

void NewProjectDialog::validate() {
  const bool copy = m_copy->isChecked();
  m_initialRow->setVisible(copy && m_choices.size() > 1);
  const bool name = ProjectFiles::validFolderName(m_name->text());
  const bool title = m_title->text().find_first_not_of(" \t") != std::string_view::npos;
  const bool location = startup::path(m_location->text()).is_absolute();
  m_developer = glacier::Application::developerMode();
  const bool eligible = m_installed || (m_developer && m_allowMissing);
  m_buttons.at(0)->setEnabled(eligible && name && title && location);
  if (!eligible) {
    m_status->setText(trFormat("Choose an RPG Maker {} installation folder to create this project.", m_mz->isChecked() ? "MZ" : "MV"));
  } else if (!name) {
    m_status->setText(tr("Enter a valid folder name without path separators."));
  } else if (!title) {
    m_status->setText(tr("Enter a game title."));
  } else if (!location) {
    m_status->setText(tr("Choose an existing folder for the project."));
  } else if (!copy) {
    m_status->setText(m_copy->isEnabled() ? tr("Blank projects include a map and database, without a runtime or assets.")
                                          : tr("No example project is available. A blank project has no runtime or assets."));
  } else {
    m_status->setText(trFormat("A new folder named “{}” will be created at this location.", m_name->text()));
  }
}

void NewProjectDialog::submit() {
  if (!isOpen() || busy() || !m_buttons.at(0)->isEnabled()) {
    return;
  }

  const auto location = startup::path(m_location->text());
  if (!directory(location)) {
    m_status->setText(tr("Choose an existing folder for the project."));
    return;
  }

  const auto path = location / startup::path(m_name->text());
  if (!freeName(path)) {
    m_status->setText(tr("This name is already in use or unavailable. Choose another name or location."));
    return;
  }

  const bool mz = m_mz->isChecked();
  const bool copy = m_copy->isChecked();
  const bool allowMissing = glacier::Application::developerMode() && m_allowMissing;
  if (!ProjectFiles::available(m_example, mz, InitialData::Blank, allowMissing)) {
    m_installed = false;
    validate();
    return;
  }

  const auto starter = mz ? m_choice : InitialData::Basic;
  ProjectFiles::NewProject request{
      .directory = path,
      .isMZ = mz,
      .version = {},
      .example = m_example,
      .gameTitle = std::string(m_title->text()),
      .extensionsEnabled = m_extensions->isChecked(),
      .initialData = copy ? starter : InitialData::Blank,
      .locale = m_locale,
      .allowMissingEngines = allowMissing,
  };
  setBusy(true);
  m_done.store(false, std::memory_order_relaxed);
  m_status->setText(tr("Creating project..."));
  m_worker = std::jthread([this, request = std::move(request), version = m_engines.at(engineIndex(mz)).version](const std::stop_token& stop) mutable {
    request.version = ProjectFiles::initialVersion(request.example, request.isMZ, version);
    m_result = ProjectFiles::create(request, stop);
    m_done.store(true, std::memory_order_release);
  });
}

void NewProjectDialog::setBusy(bool active) {
  setClosable(!active);
  m_body->setEnabled(!active);
  m_buttons.at(0)->setEnabled(!active);
  m_buttons.at(1)->setEnabled(true);
}

void NewProjectDialog::cancel() {
  if (busy()) {
    m_worker.request_stop();
    m_status->setText(tr("Cancelling..."));
    m_buttons.at(1)->setEnabled(false);
    return;
  }

  reject();
}

void NewProjectDialog::poll() {
  if (!isOpen()) {
    return;
  }

  m_picker.poll();
  m_initial->pollPopupEvents();
  if (!busy() && m_developer != glacier::Application::developerMode()) {
    validate();
  }

  if (!busy() || !m_done.load(std::memory_order_acquire)) {
    return;
  }

  const bool stopped = m_worker.get_stop_token().stop_requested();
  m_worker.join();
  setBusy(false);
  // Publication can win a race with Cancel. In that case report success.
  if (m_result) {
    m_selected = std::move(*m_result);
    accept();
  } else if (stopped) {
    reject();
  } else {
    m_status->setText(tr("Could not create the project. Check the template, available space and folder permissions."));
  }
}

void NewProjectDialog::remember(glacier::Settings& settings) const {
  if (m_selected.empty()) {
    return;
  }

  startup::rememberExtensions(settings, m_selected.parent_path(), m_extensions->isChecked());
  settings.setValue("projectBaseDirectory", toText(m_selected.parent_path().parent_path()));
  for (size_t index = 0; index < m_engines.size(); ++index) {
    if (m_engines.at(index).chosen) {
      settings.setValue(MAKER_KEYS.at(index), toText(m_engines.at(index).maker));
    }
  }
}

void NewProjectDialog::layout(glacier::Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {.width = 560, .height = 378});
  placeControls();
}

void NewProjectDialog::placeControls() {
  m_rtl = isRightToLeft();
  m_form->setGeometry(contentsRect().inset({.left = 12, .top = 10, .right = 12, .bottom = 4}));
  m_box.layout(m_footer->geometry(), m_buttons);
}

void NewProjectDialog::handle(render::Renderer& renderer, const render::InputEvent& event, glacier::Rect area) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.handle(event, area);
    return;
  }

  if (m_initial->isPopupVisible()) {
    m_initial->handlePopupEvent(event);
    return;
  }

  if (handleMove(event, area)) {
    if (isOpen()) {
      placeControls();
    }

    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  if (event.type == KeyEscape) {
    cancel();
    return;
  }

  if (!busy() && m_initialRow->isVisible() &&
      ((event.type == MouseDown && event.button == 1 && m_initial->geometry().contains({.x = event.x, .y = event.y})) ||
       (m_initial->isFocused() && (event.type == KeySpace || event.type == KeyEnter)))) {
    glacier::FocusChain(*m_form).handleEvent(event);
    m_initial->showPopup(renderer);
    return;
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter) {
    submit();
  }

  if (m_pick != Picker::None && isOpen() && !busy()) {
    const bool maker = m_pick == Picker::Maker;
    const bool mz = m_mz->isChecked();
    const auto folder = maker ? m_engines.at(engineIndex(mz)).maker : startup::path(m_location->text());
    const auto title = maker ? trFormat("Choose RPG Maker {} installation", mz ? "MZ" : "MV") : tr("Choose project location");
    m_picker.open({.mode = glacier::FileDialog::Mode::Directory, .title = title, .directory = directory(folder) ? folder : defaultLocation()}, &renderer.window());
  }
}

void NewProjectDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  Dialog::render(renderer, theme);
  if (m_initial->isPopupVisible()) {
    m_initial->renderPopup(renderer, theme);
  }

  if (m_picker.isOpen()) {
    m_picker.render(renderer, theme);
  }
}
} // namespace editor
