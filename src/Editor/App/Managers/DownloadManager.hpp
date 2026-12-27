#ifndef ORE_DOWNLOAD_MANAGER_HPP
#define ORE_DOWNLOAD_MANAGER_HPP

#include "Editor/App/Managers/DownloadTransport.hpp"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace editor {
// One UI-owned queue for every open view. Only the transport runs on the
// worker. Closing a view never implicitly cancels or retries its transfers.
class DownloadManager final {
public:
  using Id = std::uint64_t;
  using Fetch = std::function<download::Catalog(std::stop_token)>;
  using Install = std::function<download::Result(const download::Package&, const std::filesystem::path&, std::stop_token, const download::Report&)>;

  struct Entry {
    Id id{};
    download::Package package;
    download::Progress progress;
    download::Error code{};
    std::string error;
    bool cancelling{};

    [[nodiscard]] bool finished() const;
    [[nodiscard]] bool canRetry() const;
  };

  DownloadManager();
  DownloadManager(std::filesystem::path versions, Install install, Fetch fetch = {});
  DownloadManager(const DownloadManager&) = delete;
  DownloadManager& operator=(const DownloadManager&) = delete;
  DownloadManager(DownloadManager&&) = delete;
  DownloadManager& operator=(DownloadManager&&) = delete;
  ~DownloadManager();

  [[nodiscard]] bool available() const {
    return m_versions.is_absolute() && static_cast<bool>(m_install);
  }

  [[nodiscard]] const std::vector<Entry>& entries() const {
    return m_entries;
  }

  [[nodiscard]] const Entry* find(Id id) const;

  [[nodiscard]] std::uint64_t revision() const {
    return m_revision;
  }

  [[nodiscard]] std::uint64_t installations() const {
    return m_installations;
  }

  [[nodiscard]] bool busy() const {
    return refreshing() || m_active != 0 || !m_pending.empty();
  }

  // Only an explicit refresh requests release metadata. A failed or
  // cancelled check leaves the last useful list available to every view.
  [[nodiscard]] bool canRefresh() const {
    return static_cast<bool>(m_fetch);
  }

  [[nodiscard]] bool refreshing() const {
    return m_lookup.joinable();
  }

  [[nodiscard]] bool cancellingRefresh() const {
    return refreshing() && m_lookup.get_stop_token().stop_requested();
  }

  [[nodiscard]] const download::Catalog& catalog() const {
    return m_catalog;
  }

  [[nodiscard]] std::uint64_t catalogRevision() const {
    return m_catalogRevision;
  }

  bool refresh();
  bool cancelRefresh();

  // A duplicate request returns its existing ID. Zero denotes a
  // rejected request. Version numbers use x.y.z without a leading v.
  [[nodiscard]] Id enqueue(download::Package package);
  bool cancel(Id id);
  bool retry(Id id);
  bool remove(Id id);
  void poll();

private:
  struct Mailbox;
  struct CatalogResult;
  void pollCatalog();
  Entry* entry(Id id);
  void startNext();
  std::filesystem::path m_versions;
  Install m_install;
  std::vector<Entry> m_entries;
  std::deque<Id> m_pending;
  Id m_next{1};
  Id m_active{};
  std::uint64_t m_revision{};
  std::uint64_t m_installations{};
  std::shared_ptr<Mailbox> m_mail;
  std::jthread m_worker;

  Fetch m_fetch;
  download::Catalog m_catalog;
  std::uint64_t m_catalogRevision{};
  std::shared_ptr<CatalogResult> m_result;
  std::jthread m_lookup;
};
} // namespace editor

#endif
