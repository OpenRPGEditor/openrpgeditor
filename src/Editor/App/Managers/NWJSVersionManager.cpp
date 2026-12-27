#include "Editor/App/Managers/NWJSVersionManager.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadView.hpp"
#include "Editor/App/Managers/NWJSRuntime.hpp"
#include "Editor/App/Managers/NWJSVersionManager.ui.hpp"
#include "Editor/App/StartupProject.hpp"

#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace render = glacier::render;
using glacier::tr;
using glacier::trFormat;

NWJSVersionManager::NWJSVersionManager(DownloadManager& manager)
: Dialog(tr("NWJS Version Manager"))
, m_manager(&manager)
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);

  FormBindings form(*m_form, "NWJSVersionManager");
  if (!form.load<glacier::generated::NWJS_VERSION_MANAGER>()) {
    return;
  }

  glacier::PushButton* refreshButton{};
  glacier::PushButton* browse{};
  form.bind(m_choice, "runtimeChoice");
  form.bind(refreshButton, "runtimeRefresh");
  form.bind(m_path, "runtimePath");
  form.bind(browse, "runtimeBrowse");
  form.bind(m_status, "runtimeStatus");
  form.bind(m_pane, "downloadPane");
  form.bind(m_footer, "runtimeFooter");
  form.bind(m_play, "runtimePlay");
  form.bind(m_buttons.at(0), "runtimeAccept");
  form.bind(m_buttons.at(1), "runtimeCancel");
  if (!form.valid()) {
    return;
  }

  m_downloads = m_pane->emplaceChild<DownloadView>(manager);
  m_ready = m_downloads->ready();
  if (!m_ready) {
    return;
  }

  m_choice->currentIndexChanged.connect([this](int index) {
    choose(index);
  });
  m_path->textChanged.connect([this](std::string_view) {
    custom();
  });
  browse->clicked.connect([this] {
    m_pick = true;
  });
  refreshButton->clicked.connect([this] {
    rescan();
  });
  m_picker.accepted.connect([this] {
    m_path->setText(NWJSRuntime::pathText(m_picker.selectedPath()));
    custom();
  });

  m_play->clicked.connect([this] {
    submit(true);
  });
  m_buttons.at(0)->clicked.connect([this] {
    submit(false);
  });
  m_buttons.at(1)->clicked.connect([this] {
    reject();
  });
  finished.connect([this](glacier::DialogCode) {
    m_pick = false;
    if (m_picker.isOpen()) {
      m_picker.reject();
    }

    m_choice->hidePopup();
    m_downloads->resetInput();
    m_form->handleEvent({.type = render::InputEventType::FocusLost});
  });
}

bool NWJSVersionManager::open(std::string_view saved, bool canPlay, const NWJSRuntime::Sources* sources) {
  if (!m_ready || isOpen()) {
    return false;
  }

  setTitle(tr("NWJS Version Manager"));
  m_canPlay = canPlay;
  m_sources = (sources != nullptr) ? *sources : NWJSRuntime::sources();
  m_downloads->resetInput();
  refresh(std::string(saved), saved.empty());
  setOpen(true);
  return true;
}

void NWJSVersionManager::refresh(std::string path, bool automatic) {
  m_installed = m_manager->installations();
  m_installs = NWJSRuntime::discover(m_sources);
  std::vector<std::string> labels{tr("Automatic (ORE_NWJS or PATH)")};
  int selectedIndex = automatic ? 0 : static_cast<int>(m_installs.size()) + 1;
  for (const auto& runtime : m_installs) {
    if (!automatic && runtime.executable == path) {
      selectedIndex = static_cast<int>(labels.size());
    }

    labels.push_back(runtime.label);
  }

  labels.push_back(tr("Custom executable…"));
  m_loading = true;
  m_choice->setItems(std::move(labels));
  m_choice->setCurrentIndex(selectedIndex);
  m_path->setText(automatic ? NWJSRuntime::resolve({}, &m_sources) : std::move(path));
  m_loading = false;
  validate();
}

void NWJSVersionManager::rescan() {
  refresh(std::string(m_path->text()), m_choice->currentIndex() == 0);
}

void NWJSVersionManager::choose(int index) {
  if (m_loading || index < 0) {
    return;
  }

  m_loading = true;
  if (index == 0) {
    m_path->setText(NWJSRuntime::resolve({}, &m_sources));
  } else if (static_cast<std::size_t>(index) <= m_installs.size()) {
    m_path->setText(m_installs.at(index - 1).executable);
  }

  m_loading = false;
  validate();
}

void NWJSVersionManager::custom() {
  if (m_loading) {
    return;
  }

  m_loading = true;
  m_choice->setCurrentIndex(static_cast<int>(m_installs.size()) + 1);
  m_loading = false;
  validate();
}

void NWJSVersionManager::validate() {
  const bool automatic = m_choice->currentIndex() == 0;
  const auto path = m_path->text();
  const bool valid = !path.empty() && !NWJSRuntime::resolve(path, &m_sources).empty();
  m_buttons.at(0)->setEnabled(automatic || valid);
  m_play->setEnabled(m_canPlay && valid);
  if (!valid) {
    m_status->setText(automatic ? tr("No runtime was found in ORE_NWJS or PATH. Choose an executable or download a version below.") : tr("Choose an existing NW.js executable using its full path."));
    return;
  }

  const auto current = std::ranges::find(m_installs, path, &NWJSRuntime::Installation::executable);
  const auto label = current == m_installs.end() ? tr("Custom executable") : current->label;
  const auto latest = m_installs.empty() || m_installs.front().version.empty() ? tr("None") : m_installs.front().version;
  m_status->setText(trFormat("Current version: {}    Latest installed: {}", label, latest));
}

void NWJSVersionManager::submit(bool play) {
  if (!isOpen()) {
    return;
  }

  validate();
  if (!(play ? m_play : m_buttons.at(0))->isEnabled()) {
    return;
  }

  auto path = m_choice->currentIndex() == 0 ? std::string{} : std::string(m_path->text());
  accept();
  selected.emit(std::move(path));
  if (play) {
    playRequested.emit();
  }
}

void NWJSVersionManager::poll() {
  if (!isOpen()) {
    return;
  }

  m_picker.poll();
  m_choice->pollPopupEvents();
  m_downloads->poll();
  if (m_installed != m_manager->installations() && !m_choice->isPopupVisible()) {
    rescan();
  }
}

void NWJSVersionManager::layout(glacier::Rect area) {
  if (isOpen()) {
    layoutIn(area, {.width = 700, .height = 596});
    placeControls();
  }
}

void NWJSVersionManager::placeControls() {
  m_rtl = isRightToLeft();
  m_form->setGeometry(contentsRect().inset({.left = 12, .top = 10, .right = 12, .bottom = 6}));
  m_downloads->setGeometry(m_pane->geometry());
  m_box.layout(m_footer->geometry(), m_buttons, {m_play});
}

void NWJSVersionManager::handle(render::Renderer& renderer, const render::InputEvent& event, glacier::Rect area) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.handle(event, area);
    return;
  }

  if (m_choice->isPopupVisible()) {
    m_choice->handlePopupEvent(event);
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  if (m_downloads->intercept(renderer, event, *m_form)) {
    return;
  }

  if (handleMove(event, area)) {
    if (isOpen()) {
      placeControls();
    }

    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if ((event.type == MouseDown && event.button == 1 && m_choice->geometry().contains({.x = event.x, .y = event.y})) || (m_choice->isFocused() && (event.type == KeySpace || event.type == KeyEnter))) {
    if (event.type == MouseDown) {
      glacier::FocusChain(*m_form).handleEvent(event);
    }

    m_choice->showPopup(renderer);
    return;
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter && m_path->isFocused()) {
    submit(false);
  }

  if (m_pick && isOpen()) {
    m_pick = false;
    const auto directory = startup::path(m_path->text()).parent_path();
    m_picker.open({.mode = glacier::FileDialog::Mode::OpenFile, .title = tr("Choose NW.js executable"), .directory = directory}, &renderer.window());
  }
}

void NWJSVersionManager::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38F));
  Dialog::render(renderer, theme);
  if (m_choice->isPopupVisible()) {
    m_choice->renderPopup(renderer, theme);
  }

  m_downloads->renderPopups(renderer, theme);
  if (m_picker.isOpen()) {
    m_picker.render(renderer, theme);
  }
}
} // namespace editor
