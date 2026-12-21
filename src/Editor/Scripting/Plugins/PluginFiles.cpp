#include "Editor/Scripting/Plugins/PluginFiles.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "glacier/core/SettingsManager.hpp"
#include "glacier/core/Translation.hpp"

#include <array>
#include <memory>
#include <type_traits>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ore::script {
namespace {
namespace fs = std::filesystem;

template <class Char>
bool validComponent(std::basic_string_view<Char> part) {
  if (part.empty() || part.size() > 255 || part.ends_with('.') || part.ends_with(' ')) {
    return false;
  }

  for (Char c : part) {
    const auto u = static_cast<std::make_unsigned_t<Char>>(c);
    if (u < 32 || u == 127 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
      return false;
    }
  }
#ifdef _WIN32
  // Win32 also recognizes device names followed by a file extension.
  const auto stem = part.substr(0, part.find('.'));
  std::string device;
  for (auto c : stem) {
    if (c >= 'a' && c <= 'z') {
      c -= 'a' - 'A';
    }

    if (c != ' ') {
      device.push_back(static_cast<char>(c));
    }
  }

  if (device == "CON" || device == "CONIN$" || device == "CONOUT$" || device == "PRN" || device == "AUX" || device == "NUL" ||
      (device.size() == 4 && (device.starts_with("COM") || device.starts_with("LPT")))) {
    return false;
  }
#endif
  return true;
}

bool appendPath(std::string_view name, std::vector<fs::path>& components) {
  if (name.empty() || name.size() > 4096) {
    return false;
  }

  for (;;) {
    auto slash = name.find('/');
    const auto part = name.substr(0, slash);
    if (!validComponent(part)) {
      return false;
    }
#ifdef _WIN32
    // Avoid the platform path constructor's throwing UTF-8 conversion.
    std::array<wchar_t, 256> wide{};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, part.data(), int(part.size()), wide.data(), int(wide.size()));
    if (!count) {
      return false;
    }

    components.emplace_back(std::wstring_view(wide.data(), size_t(count)));
#else
    components.emplace_back(part);
#endif
    if (slash == name.npos) {
      return true;
    }

    name.remove_prefix(slash + 1);
  }
}

#ifdef _WIN32
struct CloseFile {
  void operator()(HANDLE handle) const {
    CloseHandle(handle);
  }
};

using Handle = std::unique_ptr<void, CloseFile>;

bool readFile(fs::path path, const std::vector<fs::path>& components, std::string& bytes, size_t maxBytes) {
  // Retain parent directory handles without delete or write sharing so
  // ancestors cannot be exchanged while opening a child. Reject junctions too.
  std::vector<Handle> parents;
  for (size_t i = 0; i <= components.size(); ++i) {
    if (i) {
      path /= components[i - 1];
    }

    const bool directory = i != components.size();
    const DWORD flags = FILE_FLAG_OPEN_REPARSE_POINT | (directory ? FILE_FLAG_BACKUP_SEMANTICS : 0);
    const auto raw = CreateFileW(path.c_str(), directory ? FILE_READ_ATTRIBUTES : GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, flags, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
      return false;
    }

    Handle file(raw);
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(raw, &info) || GetFileType(raw) != FILE_TYPE_DISK || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory) {
      return false;
    }

    if (directory) {
      parents.push_back(std::move(file));
      continue;
    }

    if (info.nNumberOfLinks != 1 || info.nFileSizeHigh || info.nFileSizeLow > maxBytes) {
      return false;
    }

    bytes.resize(info.nFileSizeLow);
    if (bytes.empty()) {
      return true;
    }

    DWORD count{};
    return ReadFile(raw, bytes.data(), info.nFileSizeLow, &count, nullptr) && count == info.nFileSizeLow;
  }

  return false;
}
#else
bool readFile(const fs::path& config, const std::vector<fs::path>& components, std::string& bytes, size_t maxBytes) {
  // Resolve one component at a time relative to an already-open directory.
  // O_NONBLOCK prevents a FIFO from hanging the UI before fstat rejects it.
  constexpr int flags = O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
  int directory = ::open(config.c_str(), flags | O_DIRECTORY);
  if (directory < 0) {
    return false;
  }

  for (size_t i = 0; i < components.size(); ++i) {
    const bool last = i + 1 == components.size();
    const int next = ::openat(directory, components[i].c_str(), flags | (last ? 0 : O_DIRECTORY));
    ::close(directory);
    if (next < 0) {
      return false;
    }

    directory = next;
  }

  const int file = directory;
  struct stat info{};
  if (::fstat(file, &info) != 0 || !S_ISREG(info.st_mode) || info.st_nlink != 1 || info.st_size < 0 || static_cast<uintmax_t>(info.st_size) > maxBytes) {
    ::close(file);
    return false;
  }

  bytes.resize(static_cast<size_t>(info.st_size));
  size_t pos = 0;
  while (pos < bytes.size()) {
    const auto count = ::read(file, bytes.data() + pos, bytes.size() - pos);
    if (count < 0 && errno == EINTR) {
      continue;
    }

    if (count <= 0) {
      break;
    }

    pos += static_cast<size_t>(count);
  }

  ::close(file);
  return pos == bytes.size();
}
#endif

bool readRelative(const fs::path& root, std::vector<fs::path> components, std::string_view relativeName, std::string& bytes, glacier::DiagnosticBag& diagnostics, size_t maxBytes) {
  if (!appendPath(relativeName, components)) {
    bytes.clear();
    diagnostics.error("{}", glacier::tr("Expected a relative file path inside the selected directory"));
    return false;
  }

  std::string result;
  if (!readFile(root, components, result, maxBytes)) {
    diagnostics.error("{}", glacier::trFormat("Cannot read file '{}' as a regular file within the {} byte limit", relativeName, maxBytes));
    bytes.clear();
    return false;
  }

  bytes = std::move(result);
  return true;
}
} // namespace

bool PluginFiles::read(const fs::path& directory, std::string_view relativeName, std::string& bytes, glacier::DiagnosticBag& diagnostics, size_t maxBytes) {
  const auto root = directory.parent_path();
  const auto name = directory.filename();
  if (!PluginPaths::installed(root) || !validComponent(std::basic_string_view<fs::path::value_type>(name.native()))) {
    bytes.clear();
    diagnostics.error("{}", glacier::tr("Plugin files require an installed plugin directory"));
    return false;
  }

  // The user may link an entire development plugin. Never follow a link inside it.
  std::error_code error;
  const auto resolved = fs::canonical(directory, error);
  if (error || resolved == resolved.root_path() || fs::canonical(root, error) != root || error) {
    bytes.clear();
    diagnostics.error("{}", glacier::tr("Invalid plugin installation path"));
    return false;
  }

  return readRelative(resolved, {}, relativeName, bytes, diagnostics, maxBytes);
}

bool PluginFiles::readProject(const fs::path& projectRoot, std::string_view relativeName, std::string& bytes, glacier::DiagnosticBag& diagnostics, size_t maxBytes) {
  if (!projectRoot.is_absolute() || projectRoot.lexically_normal() == projectRoot.root_path() || projectRoot.native().find(fs::path::value_type{}) != fs::path::string_type::npos) {
    bytes.clear();
    diagnostics.error("{}", glacier::tr("An active project is required to read project files"));
    return false;
  }

  auto root = projectRoot.lexically_normal();
  if (root.filename().empty()) {
    root = root.parent_path();
  }

  return readRelative(root, {}, relativeName, bytes, diagnostics, maxBytes);
}
} // namespace ore::script
