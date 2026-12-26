#ifndef RPGM_DATABASE_DATABASE_SAVE_HPP
#define RPGM_DATABASE_DATABASE_SAVE_HPP

#include "Database/DatabaseDocuments.hpp"
#include "Database/DocumentSource.hpp"
#include "Utils/AtomicFile.hpp"

#include <algorithm>
#include <deque>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace rpgm {
// Prepare every document before replacing any. Each file retains its own
// atomic swap and recovery record if a later replacement fails.
class DatabaseSave {
public:
  using Path = std::filesystem::path;
  using Accepted = std::function<void(std::string)>;

  [[nodiscard]] bool stage(const Path& file, std::optional<std::string> source, std::string bytes, Accepted accepted = {}, DatabaseDocuments::Input original = {}) {
    const auto path = file.lexically_normal();
    if (m_closed || std::ranges::any_of(m_pending, [&](const auto& item) {
          return item.path == path;
        })) {
      return fail(path);
    }

    auto& item = m_pending.emplace_back(path, std::move(source), std::move(bytes), std::move(accepted), std::move(original));
    std::optional<std::string_view> expected;
    if (item.source) {
      expected = *item.source;
    }

    if (!item.output.stageChecked(item.bytes, expected)) {
      return fail(path);
    }

    return true;
  }

  [[nodiscard]] bool commit() {
    if (std::exchange(m_closed, true)) {
      return false;
    }

    // A later editor can take time to encode. Check all inputs again before
    // publishing any changes. AtomicFile also checks each destination at swap.
    for (const auto& item : m_pending) {
      if (!item.unchanged()) {
        return fail(item.path);
      }
    }

    for (auto& item : m_pending) {
      const auto mode = item.source ? AtomicFile::Mode::Replace : AtomicFile::Mode::Create;
      if (!item.output.commit(mode)) {
        return fail(item.path);
      }

      if (item.accepted) {
        item.accepted(std::move(item.bytes));
      }
    }

    return true;
  }

  [[nodiscard]] const Path& failedFile() const {
    return m_failed;
  }

private:
  struct Pending {
    Path path;
    std::optional<std::string> source;
    std::string bytes;
    Accepted accepted;
    DatabaseDocuments::Input original;
    AtomicFile output;

    Pending(Path file, std::optional<std::string> previous, std::string next, Accepted onCommit, DatabaseDocuments::Input cached)
    : path(std::move(file))
    , source(std::move(previous))
    , bytes(std::move(next))
    , accepted(std::move(onCommit))
    , original(std::move(cached))
    , output(path) {}

    [[nodiscard]] bool unchanged() const {
      if (source) {
        if (!matchesSource(path, *source)) {
          return false;
        }
      } else {
        std::error_code error;
        if (std::filesystem::symlink_status(path, error).type() != std::filesystem::file_type::not_found) {
          return false;
        }
      }

      const auto* documents = activeDocuments(path.parent_path());
      const auto cached = documents != nullptr ? documents->find(path) : nullptr;
      // A controller may already have checked that a reformatted file
      // has the same contents as the original managed document.
      return !cached || (source && (cached->source() == *source || (original && cached->source() == original->source())));
    }
  };

  bool fail(const Path& path) {
    m_closed = true;
    m_failed = path;
    return false;
  }

  std::deque<Pending> m_pending;
  Path m_failed;
  bool m_closed{};
};
} // namespace rpgm

#endif
