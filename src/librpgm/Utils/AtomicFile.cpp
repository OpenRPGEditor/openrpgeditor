#include "Utils/AtomicFile.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fcntl.h>
#include <format>
#include <optional>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <sys/file.h>
#include <unistd.h>
#endif

namespace rpgm {
namespace {
namespace fs = std::filesystem;

// Lock the record for the lifetime of a writer or recovery attempt. A second
// editor must never offer to recover a save that is still in progress.
int lockRecord(const fs::path& path, bool create) {
#ifdef _WIN32
  int fd = -1;
  const int flags = _O_BINARY | _O_NOINHERIT | (create ? _O_WRONLY | _O_CREAT | _O_EXCL : _O_RDONLY);
  return _wsopen_s(&fd, path.c_str(), flags, _SH_DENYRW, _S_IREAD | _S_IWRITE) ? -1 : fd;
#else
  const int flags = O_NOFOLLOW | O_CLOEXEC | (create ? O_WRONLY | O_CREAT | O_EXCL : O_RDONLY | O_NONBLOCK);
  const int fd = ::open(path.c_str(), flags, 0600);
  if (fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) != 0) {
    ::close(fd);
    return -1;
  }

  return fd;
#endif
}

void unlock(int fd) {
  if (fd < 0) {
    return;
  }
#ifdef _WIN32
  _close(fd);
#else
  ::close(fd);
#endif
}

bool syncFile(const fs::path& path) {
#ifdef _WIN32
  const int fd = _wopen(path.c_str(), _O_WRONLY | _O_BINARY | _O_NOINHERIT);
  if (fd < 0) {
    return false;
  }

  const bool saved = _commit(fd) == 0;
  return _close(fd) == 0 && saved;
#else
  const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) {
    return false;
  }

  const bool saved = ::fsync(fd) == 0;
  return ::close(fd) == 0 && saved;
#endif
}

bool syncDirectory(const fs::path& path) {
#ifdef _WIN32
  // MoveFileExW uses MOVEFILE_WRITE_THROUGH during publication.
  (void)path;
  return true;
#else
  const int fd = ::open(path.empty() ? "." : path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (fd < 0) {
    return false;
  }

  const bool saved = ::fsync(fd) == 0;
  return ::close(fd) == 0 && saved;
#endif
}

bool writeRecord(int fd, const std::string& manifest) {
#ifdef _WIN32
  return _write(fd, manifest.data(), static_cast<unsigned>(manifest.size())) == static_cast<int>(manifest.size()) && _commit(fd) == 0;
#else
  return ::write(fd, manifest.data(), manifest.size()) == static_cast<ssize_t>(manifest.size()) && ::fsync(fd) == 0;
#endif
}

bool uniqueFile(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(fs::symlink_status(path, ec)) && !ec && fs::hard_link_count(path, ec) == 1 && !ec;
}

// A length and FNV-1a checksum detect stale originals and incomplete stages.
// This is a consistency check, not an authentication mechanism.
struct Fingerprint {
  std::uint64_t hash = 14695981039346656037ull;
  std::uint64_t size{};

  void add(std::string_view bytes) {
    size += bytes.size();
    for (unsigned char ch : bytes) {
      hash ^= ch;
      hash *= 1099511628211ull;
    }
  }

  std::string value() const {
    return std::format("{}:{:016x}", size, hash);
  }
};

std::string fingerprint(const fs::path& path, bool optional = false) {
  std::error_code ec;
  const auto status = fs::symlink_status(path, ec);
  if (optional && status.type() == fs::file_type::not_found) {
    return "-";
  }

  if (ec || !fs::is_regular_file(status)) {
    return {};
  }

  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return {};
  }

  std::array<char, 65536> buffer;
  Fingerprint result;
  do {
    input.read(buffer.data(), buffer.size());
    result.add({buffer.data(), size_t(input.gcount())});
  } while (input);
  if (!input.eof() || input.bad()) {
    return {};
  }

  return result.value();
}

std::string describe(const fs::path& destination, const fs::path& temporary, const std::string& original) {
  if (original.empty() || !uniqueFile(temporary)) {
    return {};
  }

  const auto replacement = fingerprint(temporary);
  if (replacement.empty()) {
    return {};
  }

  const auto file = destination.filename().u8string();
  return std::format("ORE1\n{}\n{}\n{}", original, replacement, std::string_view(reinterpret_cast<const char*>(file.data()), file.size()));
}

bool publish(const fs::path& temporary, const fs::path& destination, bool create) {
#ifdef _WIN32
  const auto flags = MOVEFILE_WRITE_THROUGH | (create ? 0 : MOVEFILE_REPLACE_EXISTING);
  return MoveFileExW(temporary.c_str(), destination.c_str(), flags) != 0;
#else
  std::error_code ec;
  if (create) {
    fs::create_hard_link(temporary, destination, ec);
    if (ec) {
      return false;
    }

    fs::remove(temporary, ec);
  } else {
    fs::rename(temporary, destination, ec);
    if (ec) {
      return false;
    }
  }

  return syncDirectory(destination.parent_path());
#endif
}

void removeFile(const fs::path& path) {
  std::error_code ec;
  if (!path.empty() && fs::is_regular_file(fs::symlink_status(path, ec))) {
    fs::remove(path, ec);
  }
}

std::optional<fs::path> destinationOf(const fs::path& record) {
  // Derive all paths from the record's own filename. Never trust a directory
  // or a destination supplied by the contents of a project file.
  const auto name = record.filename().u8string();
  constexpr std::u8string_view prefix = u8".ore-save-";
  constexpr std::u8string_view suffix = u8".ready";
  if (!name.ends_with(suffix)) {
    return {};
  }

  const auto pos = name.rfind(prefix);
  if (pos == name.npos || pos == 0) {
    return {};
  }

  const auto token = name.substr(pos + prefix.size(), name.size() - pos - prefix.size() - suffix.size());
  if (token.empty() || token.find_first_not_of(u8"0123456789-") != token.npos) {
    return {};
  }

  const auto file = name.substr(0, pos);
  if (file == u8"." || file == u8".." || file.find_first_of(u8"/\\:") != file.npos) {
    return {};
  }

  return record.parent_path() / fs::path(file);
}

enum class Action {
  Inspect,
  Recover,
  Discard
};

bool process(const PendingSave& save, Action action) {
  auto temporary = save.record;
  temporary.replace_extension(".tmp");
  if (destinationOf(save.record) != save.destination || !uniqueFile(save.record) || !uniqueFile(temporary)) {
    return false;
  }

  const int fd = lockRecord(save.record, false);
  if (fd < 0) {
    return false;
  }

  std::array<char, 4096> buffer;
#ifdef _WIN32
  const auto size = _read(fd, buffer.data(), static_cast<unsigned>(buffer.size()));
#else
  const auto size = ::read(fd, buffer.data(), buffer.size());
#endif
  const auto original = fingerprint(save.destination, true);
  const bool verified = size > 0 && size < static_cast<int>(buffer.size()) && std::string_view(buffer.data(), size) == describe(save.destination, temporary, original);
  const bool success = verified && (action != Action::Recover || publish(temporary, save.destination, original == "-"));
  unlock(fd);
  if (success && action != Action::Inspect) {
    std::error_code ec;
    if (action == Action::Discard && !fs::remove(temporary, ec)) {
      return false;
    }

    if (!fs::remove(save.record, ec)) {
      return false;
    }

    return syncDirectory(save.record.parent_path());
  }

  return success;
}
} // namespace

AtomicFile::AtomicFile(fs::path destination)
: m_destination(std::move(destination)) {}

AtomicFile::~AtomicFile() {
  unlock(m_lock);
  removeFile(m_record);
  removeFile(m_temporary);
}

bool AtomicFile::stage(std::string_view bytes) {
  return stage([bytes](std::ofstream& output) {
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  });
}

bool AtomicFile::stageChecked(std::string_view bytes, std::optional<std::string_view> source) {
  Fingerprint expected;
  if (source) {
    expected.add(*source);
  }

  return stageImpl(
      [bytes](std::ofstream& out) {
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
      },
      source ? expected.value() : "-");
}

bool AtomicFile::stage(const std::function<void(std::ofstream&)>& write) {
  return stageImpl(write, {});
}

bool AtomicFile::stageImpl(const std::function<void(std::ofstream&)>& write, std::string_view expected) {
  if (!m_temporary.empty() || !write || m_destination.filename().empty()) {
    return false;
  }

  const auto original = fingerprint(m_destination, true);
  if (original.empty() || (!expected.empty() && expected != original)) {
    return false;
  }

  static std::atomic_uint64_t serial;
  auto path = m_destination;
  path += std::format(".ore-save-{}-{}.tmp", std::chrono::steady_clock::now().time_since_epoch().count(), serial.fetch_add(1));
  std::ofstream output(path, std::ios::binary | std::ios::noreplace);
  if (!output) {
    return false;
  }

  m_temporary = path;
  std::error_code ec;
  if (original != "-") {
    const auto permissions = fs::symlink_status(m_destination, ec).permissions();
    if (ec) {
      return false;
    }

    fs::permissions(path, permissions, ec);
    if (ec) {
      return false;
    }
  }

  write(output);
  output.close();
  if (!output || !syncFile(path)) {
    return false;
  }

  auto manifest = describe(m_destination, path, original);
  if (manifest.empty()) {
    return false;
  }

  path.replace_extension(".ready");
  m_lock = lockRecord(path, true);
  if (m_lock < 0) {
    return false;
  }

  m_record = path;
  if (!writeRecord(m_lock, manifest) || !syncDirectory(path.parent_path())) {
    return false;
  }

  m_manifest = std::move(manifest);
  return true;
}

bool AtomicFile::commit(Mode mode) {
  if (m_lock < 0 || m_manifest.empty()) {
    return false;
  }

  const auto original = fingerprint(m_destination, true);
  if ((mode == Mode::Create && original != "-") || describe(m_destination, m_temporary, original) != m_manifest) {
    return false;
  }

  if (!publish(m_temporary, m_destination, original == "-")) {
    return false;
  }

  m_temporary.clear();
  unlock(std::exchange(m_lock, -1));
  removeFile(m_record);
  m_record.clear();
  return true;
}

bool writeFileAtomic(const fs::path& destination, std::string_view bytes, AtomicFile::Mode mode) {
  std::error_code ec;
  if (mode == AtomicFile::Mode::Create && fs::symlink_status(destination, ec).type() != fs::file_type::not_found) {
    return false;
  }

  AtomicFile file(destination);
  return file.stage(bytes) && file.commit(mode);
}

std::vector<PendingSave> findPendingSaves(const fs::path& directory) {
  std::vector<PendingSave> result;
  std::error_code ec;
  fs::directory_iterator it(directory, ec);
  for (; !ec && it != fs::directory_iterator{}; it.increment(ec)) {
    if (auto target = destinationOf(it->path())) {
      PendingSave save{*target, it->path()};
      if (process(save, Action::Inspect)) {
        result.push_back(std::move(save));
      }
    }
  }

  return result;
}

bool recoverSave(const PendingSave& save) {
  return process(save, Action::Recover);
}

bool discardSave(const PendingSave& save) {
  return process(save, Action::Discard);
}
} // namespace rpgm
