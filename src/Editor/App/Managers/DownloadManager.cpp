#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadTransport.hpp"
#include "Editor/App/UserData.hpp"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>

namespace editor {
namespace {
using download::Phase;

std::filesystem::path installationFolder() {
  const auto home = userDataDirectory();
  return home.empty() ? home : home / "nwjs_versions";
}
} // namespace

struct DownloadManager::Mailbox {
  std::mutex lock;
  std::optional<download::Progress> progress;
  std::optional<download::Result> result;
};

struct DownloadManager::CatalogResult {
  std::mutex lock;
  std::optional<download::Catalog> data;
};

DownloadManager::DownloadManager()
: DownloadManager(installationFolder(), download::available() ? Install(download::install) : Install{}, download::available() ? Fetch(download::catalog) : Fetch{}) {}

DownloadManager::DownloadManager(std::filesystem::path versions, Install install, Fetch fetch)
: m_versions(std::move(versions))
, m_install(std::move(install))
, m_fetch(std::move(fetch)) {}

DownloadManager::~DownloadManager() {
  // Signal both operations before either jthread destructor waits for its worker.
  m_worker.request_stop();
  m_lookup.request_stop();
}

bool DownloadManager::Entry::finished() const {
  return progress.phase == Phase::Installed || canRetry();
}

bool DownloadManager::Entry::canRetry() const {
  return progress.phase == Phase::Failed || progress.phase == Phase::Cancelled;
}

const DownloadManager::Entry* DownloadManager::find(Id id) const {
  const auto found = std::ranges::find(m_entries, id, &Entry::id);
  return found == m_entries.end() ? nullptr : &*found;
}

DownloadManager::Entry* DownloadManager::entry(Id id) {
  const auto found = std::ranges::find(m_entries, id, &Entry::id);
  return found == m_entries.end() ? nullptr : &*found;
}

DownloadManager::Id DownloadManager::enqueue(download::Package package) {
  if (!available() || !download::valid(package)) {
    return 0;
  }

  for (const auto& item : m_entries) {
    if (item.package == package) {
      return item.id;
    }
  }

  const auto id = m_next++;
  m_entries.push_back({.id = id, .package = std::move(package), .progress = {}, .error = {}});
  m_pending.push_back(id);
  ++m_revision;
  return id;
}

bool DownloadManager::cancel(Id id) {
  auto* item = entry(id);
  if (item == nullptr || item->finished() || item->cancelling) {
    return false;
  }

  if (m_active == id) {
    item->cancelling = true;
    m_worker.request_stop();
  } else {
    std::erase(m_pending, id);
    item->progress.phase = Phase::Cancelled;
  }

  ++m_revision;
  return true;
}

bool DownloadManager::retry(Id id) {
  auto* item = entry(id);
  if (item == nullptr || !item->canRetry() || !available()) {
    return false;
  }

  item->progress = {};
  item->error.clear();
  item->code = download::Error::None;
  m_pending.push_back(id);
  ++m_revision;
  return true;
}

bool DownloadManager::remove(Id id) {
  const auto* item = find(id);
  if (item == nullptr || !item->finished()) {
    return false;
  }

  std::erase_if(m_entries, [id](const Entry& value) {
    return value.id == id;
  });
  ++m_revision;
  return true;
}

void DownloadManager::startNext() {
  if (m_active != 0 || m_pending.empty()) {
    return;
  }

  m_active = m_pending.front();
  m_pending.pop_front();
  auto& next = *entry(m_active);
  next.progress.phase = Phase::Downloading;
  ++m_revision;
  m_mail = std::make_shared<Mailbox>();
  m_worker = std::jthread([mail = m_mail, target = next.package, folder = m_versions, install = m_install](std::stop_token stop) {
    const auto report = [mail](download::Progress progress) {
      if (progress.phase == Phase::Downloading || progress.phase == Phase::Verifying || progress.phase == Phase::Extracting) {
        const std::scoped_lock guard(mail->lock);
        mail->progress = progress;
      }
    };

    auto result = install(target, folder, std::move(stop), report);
    const std::scoped_lock guard(mail->lock);
    mail->result = std::move(result);
  });
}

bool DownloadManager::refresh() {
  if (!canRefresh() || refreshing()) {
    return false;
  }

  ++m_catalogRevision;
  m_result = std::make_shared<CatalogResult>();
  m_lookup = std::jthread([result = m_result, fetch = m_fetch](std::stop_token stop) {
    auto data = fetch(std::move(stop));
    const std::scoped_lock guard(result->lock);
    result->data = std::move(data);
  });
  return true;
}

bool DownloadManager::cancelRefresh() {
  if (!refreshing() || !m_lookup.request_stop()) {
    return false;
  }

  ++m_catalogRevision;
  return true;
}

void DownloadManager::pollCatalog() {
  if (!refreshing()) {
    return;
  }

  {
    const std::scoped_lock guard(m_result->lock);
    if (!m_result->data) {
      return;
    }

    if (!cancellingRefresh()) {
      auto& catalog = *m_result->data;
      if (catalog.code == download::Error::None && catalog.error.empty()) {
        if (catalog.packages.empty()) {
          catalog.code = download::Error::Network;
        } else {
          m_catalog.packages = std::move(catalog.packages);
        }
      }

      m_catalog.code = catalog.code;
      m_catalog.error = std::move(catalog.error);
    }
  }

  m_lookup.join();
  m_result.reset();
  ++m_catalogRevision;
}

void DownloadManager::poll() {
  pollCatalog();
  if (m_active != 0) {
    auto& current = *entry(m_active);
    {
      const std::scoped_lock guard(m_mail->lock);
      if (m_mail->progress) {
        current.progress = *m_mail->progress;
        m_mail->progress.reset();
        ++m_revision;
      }

      if (!m_mail->result) {
        return;
      }

      // A successful atomic install can win a race with cancellation.
      auto& result = *m_mail->result;
      current.progress.phase = result.phase;
      current.code = result.code;
      current.error = std::move(result.error);
      current.cancelling = false;
      if (result.phase == Phase::Installed) {
        ++m_installations;
      }

      ++m_revision;
    }

    m_worker.join();
    m_mail.reset();
    m_active = 0;
  }

  startNext();
}
} // namespace editor
