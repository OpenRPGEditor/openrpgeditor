#pragma once

#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace rpgm {
struct PendingSave {
  std::filesystem::path destination;
  std::filesystem::path record;
};

// Only verified, complete saves in this directory are offered. Recovery and
// discard repeat all checks, including the fingerprint of the original file.
[[nodiscard]] std::vector<PendingSave> findPendingSaves(const std::filesystem::path& directory);
[[nodiscard]] bool recoverSave(const PendingSave& save);
[[nodiscard]] bool discardSave(const PendingSave& save);

// One same-directory replacement. An uncommitted save is removed on normal
// teardown. If the process dies after stage(), its record survives for recovery.
class AtomicFile {
public:
  enum class Mode {
    Replace,
    Create
  };

  explicit AtomicFile(std::filesystem::path destination);
  ~AtomicFile();
  AtomicFile(const AtomicFile&) = delete;
  AtomicFile& operator=(const AtomicFile&) = delete;

  [[nodiscard]] bool stage(std::string_view bytes);
  [[nodiscard]] bool stage(const std::function<void(std::ofstream&)>& write);
  // Match the source already held by the document. A missing source
  // only permits creation. commit() repeats the disk check before swapping.
  [[nodiscard]] bool stageChecked(std::string_view bytes, std::optional<std::string_view> source);
  [[nodiscard]] bool commit(Mode mode = Mode::Replace);

private:
  bool stageImpl(const std::function<void(std::ofstream&)>& write, std::string_view expected);
  std::filesystem::path m_destination;
  std::filesystem::path m_temporary;
  std::filesystem::path m_record;
  std::string m_manifest;
  int m_lock = -1;
};

[[nodiscard]] bool writeFileAtomic(const std::filesystem::path& destination, std::string_view bytes, AtomicFile::Mode mode = AtomicFile::Mode::Replace);
} // namespace rpgm
