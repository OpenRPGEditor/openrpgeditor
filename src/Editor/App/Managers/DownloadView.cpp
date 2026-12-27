#include "Editor/App/Managers/DownloadView.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadTransport.hpp"
#include "Editor/App/Managers/DownloadView.ui.hpp"
#include "Editor/App/Managers/NWJSRuntime.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
namespace {
namespace render = glacier::render;
using download::Architecture;
using download::Edition;
using download::Phase;
using download::Platform;
using glacier::tr;
using glacier::trFormat;

constexpr std::array PLATFORMS{Platform::Linux, Platform::Windows, Platform::MacOS};
constexpr std::array ARCHITECTURES{Architecture::X64, Architecture::IA32, Architecture::Arm64};

std::string systemName(Platform platform) {
  switch (platform) {
  case Platform::Linux:
    return tr("Linux");
  case Platform::Windows:
    return tr("Windows");
  case Platform::MacOS:
    return tr("macOS");
  }

  return {};
}

std::string_view architectureName(Architecture arch) {
  switch (arch) {
  case Architecture::X64:
    return "x64";
  case Architecture::IA32:
    return "ia32";
  case Architecture::Arm64:
    return "arm64";
  }

  return {};
}

float percentage(const DownloadManager::Entry& item) {
  const auto& progress = item.progress;
  if (progress.phase == Phase::Installed) {
    return 100;
  }

  return (progress.total != 0U) ? static_cast<float>(100.0 * static_cast<double>(glacier::util::min(progress.received, progress.total)) / static_cast<double>(progress.total)) : 0.F;
}

std::string status(const DownloadManager::Entry& item) {
  if (item.cancelling) {
    return tr("Cancelling…");
  }

  switch (item.progress.phase) {
  case Phase::Queued:
    return tr("Queued");
  case Phase::Downloading:
    return (item.progress.total != 0U) ? trFormat("Downloading {}%", static_cast<int>(percentage(item))) : tr("Downloading…");
  case Phase::Verifying:
    return tr("Verifying…");
  case Phase::Extracting:
    return tr("Extracting…");
  case Phase::Installed:
    return tr("Installed");
  case Phase::Cancelled:
    return tr("Cancelled");
  case Phase::Failed:
    return tr("Failed");
  }

  return {};
}

std::string sizeText(std::uint64_t bytes) {
  if (bytes >= 1024ULL * 1024) {
    return trFormat("{:.1f} MiB", static_cast<double>(bytes) / (1024ULL * 1024));
  }

  return bytes >= 1024 ? trFormat("{:.1f} KiB", static_cast<double>(bytes) / 1024) : trFormat("{} bytes", bytes);
}
} // namespace

DownloadView::DownloadView(DownloadManager& manager, bool standalone)
: m_manager(&manager)
, m_form(emplaceChild<glacier::JsonLayout>()) {

  FormBindings form(*m_form, "DownloadView");
  if (!form.load<glacier::generated::DOWNLOAD_VIEW>()) {
    return;
  }

  glacier::PushButton* close{};
  form.bind(m_version, "downloadVersion");
  form.bind(m_platform, "downloadPlatform");
  form.bind(m_arch, "downloadArch");
  form.bind(m_edition, "downloadEdition");
  form.bind(m_check, "downloadCheck");
  form.bind(m_releases, "downloadReleases");
  form.bind(m_hint, "downloadHint");
  form.bind(m_start, "downloadStart");
  form.bind(m_table, "downloads");
  form.bind(m_progress, "downloadProgress");
  form.bind(m_status, "downloadStatus");
  form.bind(m_cancel, "downloadCancel");
  form.bind(m_retry, "downloadRetry");
  form.bind(m_remove, "downloadRemove");
  form.bind(close, "downloadClose");
  m_ready = form.valid();
  if (!m_ready) {
    return;
  }

  close->setVisible(standalone);
  close->clicked.connect([this] {
    closeRequested.emit();
  });
  m_version->setPlaceholderText("0.120.0");
  m_platform->setItems({systemName(Platform::Linux), systemName(Platform::Windows), systemName(Platform::MacOS)});
  const auto host = NWJSRuntime::platformId();
  int platformIndex = 0;
  if (host == "osx") {
    platformIndex = 2;
  } else if (host == "win") {
    platformIndex = 1;
  }

  m_platform->setCurrentIndex(platformIndex);
  m_edition->setItems({tr("Release"), tr("SDK")});
  m_edition->setCurrentIndex(1);
  updateArchitectures();
  m_table->setHeaders({tr("Version"), tr("Platform"), tr("Edition"), tr("Status")});
  m_table->rowSelected.connect([this](int row) {
    if (!m_updating && row >= 0 && static_cast<std::size_t>(row) < m_ids.size()) {
      m_selected = m_ids.at(row);
      selection();
    }
  });

  m_platform->currentIndexChanged.connect([this](int) {
    updateArchitectures();
  });
  m_arch->currentIndexChanged.connect([this](int) {
    updateCatalog();
  });
  m_edition->currentIndexChanged.connect([this](int) {
    updateCatalog();
  });
  m_check->clicked.connect([this] {
    if (m_manager->refreshing()) {
      m_manager->cancelRefresh();
    } else {
      m_manager->refresh();
    }

    updateCatalog();
  });

  m_releases->currentIndexChanged.connect([this](int index) {
    if (!m_syncing && index > 0 && static_cast<std::size_t>(index) <= m_versions.size()) {
      m_version->setText(m_versions.at(index - 1));
    }
  });

  m_version->textChanged.connect([this](auto) {
    updateRequest();
  });
  m_start->clicked.connect([this] {
    enqueue();
  });
  m_cancel->clicked.connect([this] {
    if (m_manager->cancel(m_selected)) {
      updateRows();
    }
  });

  m_retry->clicked.connect([this] {
    if (m_manager->retry(m_selected)) {
      updateRows();
    }
  });

  m_remove->clicked.connect([this] {
    if (m_manager->remove(m_selected)) {
      updateRows();
    }
  });

  updateRows();
}

void DownloadView::updateArchitectures() {
  const auto index = m_platform->currentIndex();
  if (index < 0 || static_cast<std::size_t>(index) >= PLATFORMS.size()) {
    updateRequest();
    return;
  }

  const auto platform = PLATFORMS.at(index);
  const auto preferred = m_arch->currentText().empty() ? std::string(NWJSRuntime::architectureId()) : std::string(m_arch->currentText());
  m_architectures.clear();
  std::vector<std::string> labels;
  int selected{};
  for (const auto arch : ARCHITECTURES) {
    if (!download::valid({.version = "0.120.0", .platform = platform, .architecture = arch, .edition = Edition::Runtime})) {
      continue;
    }

    const auto label = architectureName(arch);
    if (label == preferred) {
      selected = static_cast<int>(labels.size());
    }

    labels.emplace_back(label);
    m_architectures.push_back(arch);
  }

  m_arch->setItems(std::move(labels));
  m_arch->setCurrentIndex(selected);
  updateCatalog();
}

download::Package DownloadView::package() const {
  std::string_view text = m_version->text();
  if (text.starts_with('v')) {
    text.remove_prefix(1);
  }

  const auto system = m_platform->currentIndex();
  const auto arch = m_arch->currentIndex();
  if (system < 0 || static_cast<std::size_t>(system) >= PLATFORMS.size() || arch < 0 || static_cast<std::size_t>(arch) >= m_architectures.size()) {
    return {};
  }

  return {.version = std::string(text), .platform = PLATFORMS.at(system), .architecture = m_architectures.at(arch), .edition = m_edition->currentIndex() == 1 ? Edition::SDK : Edition::Runtime};
}

void DownloadView::updateCatalog() {
  m_catalogRevision = m_manager->catalogRevision();
  const auto& catalog = m_manager->catalog();
  const auto request = package();
  const bool failed = catalog.code != download::Error::None || !catalog.error.empty();
  const bool loading = m_manager->refreshing();
  m_check->setVisible(m_manager->canRefresh());
  m_check->setEnabled(!m_manager->cancellingRefresh());
  if (loading) {
    m_check->setText(tr("Cancel check"));
  } else {
    m_check->setText(failed ? tr("Retry check") : tr("Check versions"));
  }
  m_check->setToolTip(loading ? tr("Stop checking for releases.") : tr("Get the release list from nwjs.io. No files will be installed."));

  m_versions.clear();
  for (const auto& item : catalog.packages) {
    if (item.platform == request.platform && item.architecture == request.architecture && item.edition == request.edition) {
      m_versions.push_back(item.version);
    }
  }

  std::vector<std::string> labels;
  if (!m_versions.empty()) {
    labels.push_back(trFormat("Choose a release (latest {})", m_versions.front()));
    labels.insert(labels.end(), m_versions.begin(), m_versions.end());
  }

  m_releases->setItems(std::move(labels));
  m_releases->setVisible(!m_versions.empty() && !loading);
  m_hint->setVisible(m_versions.empty() || loading || failed);
  if (loading) {
    m_hint->setText(m_manager->cancellingRefresh() ? tr("Cancelling…") : tr("Checking versions…"));
  } else if (failed) {
    const auto error = catalog.error.empty() ? download::message(catalog.code) : catalog.error;
    m_hint->setText(m_versions.empty() ? error : tr("Check failed"));
    m_hint->setToolTip(error);
  } else {
    m_hint->setToolTip({});
  }

  updateRequest();
  m_form->setGeometry(geometry());
}

void DownloadView::updateRequest() {
  const auto target = package();
  const bool valid = download::valid(target);
  m_start->setEnabled(m_manager->available() && valid);
  if (!m_versions.empty()) {
    const auto found = std::ranges::find(m_versions, target.version);
    m_syncing = true;
    m_releases->setCurrentIndex(found == m_versions.end() ? 0 : static_cast<int>(found - m_versions.begin()) + 1);
    m_syncing = false;
    return;
  }

  const auto& catalog = m_manager->catalog();
  if (m_manager->refreshing() || catalog.code != download::Error::None || !catalog.error.empty()) {
    return;
  }

  if (!m_manager->available()) {
    m_hint->setText(tr("Downloads unavailable. Choose an installed runtime."));
  } else if (!catalog.packages.empty()) {
    m_hint->setText(tr("No matching releases. Enter a version manually."));
  } else if (!valid) {
    m_hint->setText(tr("Enter a version or check releases online."));
  } else {
    m_hint->setText(tr("Install in OpenRPGEditor’s NW.js folder."));
  }
}

void DownloadView::enqueue() {
  if (!m_start->isEnabled()) {
    return;
  }

  const auto id = m_manager->enqueue(package());
  if (id != 0U) {
    m_selected = id;
    updateRows();
    m_table->scrollToRow(m_table->selectedRow());
  }
}

void DownloadView::selection() {
  const auto* item = m_manager->find(m_selected);
  m_cancel->setEnabled((item != nullptr) && !item->finished() && !item->cancelling);
  m_retry->setEnabled((item != nullptr) && item->canRetry());
  m_remove->setEnabled((item != nullptr) && item->finished());
  m_progress->setValue((item != nullptr) ? percentage(*item) : 0.F);
  if (item == nullptr) {
    m_status->setText(tr("No downloads. The SDK includes developer tools for debugging."));
    return;
  }

  const auto& progress = item->progress;
  if (!item->error.empty()) {
    m_status->setText(item->error);
  } else if (item->code != download::Error::None) {
    m_status->setText(download::message(item->code));
  } else if (progress.phase == Phase::Installed) {
    m_status->setText(tr("Installed. Select the runtime in NWJS Version Manager to use it on this computer."));
  } else if (progress.total != 0U) {
    m_status->setText(trFormat("{}   {} of {}", status(*item), sizeText(progress.received), sizeText(progress.total)));
  } else if (progress.received != 0U) {
    m_status->setText(trFormat("{}   {}", status(*item), sizeText(progress.received)));
  } else {
    m_status->setText(status(*item));
  }
}

void DownloadView::updateRows() {
  m_updating = true;
  const auto& entries = m_manager->entries();
  // Progress reports must not reset keyboard selection or scroll position.
  if (!std::ranges::equal(entries, m_ids, {}, &DownloadManager::Entry::id)) {
    m_table->clearRows();
    m_ids.clear();
    for (const auto& item : entries) {
      const auto& target = item.package;
      m_ids.push_back(item.id);
      m_table->addRow({target.version, trFormat("{} {}", systemName(target.platform), architectureName(target.architecture)), target.edition == Edition::SDK ? tr("SDK") : tr("Release"), {}});
    }
  }

  if (m_manager->find(m_selected) == nullptr) {
    m_selected = entries.empty() ? 0 : entries.front().id;
  }

  for (std::size_t index = 0; index < entries.size(); ++index) {
    const auto& item = entries.at(index);
    m_table->setCellText(static_cast<int>(index), 3, status(item));
    if (item.id == m_selected) {
      m_table->setSelectedRow(static_cast<int>(index));
    }
  }

  m_revision = m_manager->revision();
  m_updating = false;
  selection();
  updateRequest();
}

void DownloadView::poll() {
  if (!m_ready) {
    return;
  }

  for (auto* combo : {m_platform, m_arch, m_edition, m_releases}) {
    combo->pollPopupEvents();
  }

  if (m_catalogRevision != m_manager->catalogRevision() && !m_releases->isPopupVisible()) {
    updateCatalog();
  }

  if (m_revision != m_manager->revision()) {
    updateRows();
  }
}

void DownloadView::resetInput() {
  if (!m_ready) {
    return;
  }

  for (auto* combo : {m_platform, m_arch, m_edition, m_releases}) {
    combo->hidePopup();
  }

  m_table->handleScrollBarEvent({.type = render::InputEventType::FocusLost});
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_pointer = {};
  updateCatalog();
  updateRows();
}

void DownloadView::setGeometry(const glacier::Rect& bounds) {
  Widget::setGeometry(bounds);
  m_form->setGeometry(bounds);
}

bool DownloadView::intercept(render::Renderer& renderer, const render::InputEvent& event, glacier::Widget& host) {
  using enum render::InputEventType;
  if (!m_ready) {
    return false;
  }

  for (auto* combo : {m_platform, m_arch, m_edition, m_releases}) {
    if (combo->isPopupVisible()) {
      combo->handlePopupEvent(event);
      return true;
    }
  }

  const glacier::Vec2 point{.x = event.x, .y = event.y};
  for (auto* combo : {m_platform, m_arch, m_edition, m_releases}) {
    if (!combo->isVisible() || !combo->isEnabled()) {
      continue;
    }

    if ((event.type == MouseDown && event.button == 1 && combo->geometry().contains(point)) || (combo->isFocused() && (event.type == KeyEnter || event.type == KeySpace))) {
      if (event.type == MouseDown) {
        glacier::FocusChain(host).handleEvent(event);
      }

      combo->showPopup(renderer);
      return true;
    }
  }

  if (m_table->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseMove) {
    m_pointer = point;
    m_table->handleMouseMove(point);
  } else if (event.type == MouseLeave || event.type == FocusLost) {
    m_pointer = {};
    m_table->clearHover();
  } else if (event.type == MouseWheel && m_table->handleWheel(event.y, m_pointer)) {
    return true;
  } else if (event.type == MouseDown && event.button == 1 && m_table->geometry().contains(point)) {
    glacier::FocusChain(host).handleEvent(event);
    m_table->handleClick(point);
    return true;
  }

  return false;
}

void DownloadView::dispatch(const render::InputEvent& event) {
  if (m_ready) {
    m_form->handleEvent(event);
  }
}

void DownloadView::renderPopups(render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_ready) {
    for (auto* combo : {m_platform, m_arch, m_edition, m_releases}) {
      combo->renderPopup(renderer, theme);
    }
  }
}
} // namespace editor
