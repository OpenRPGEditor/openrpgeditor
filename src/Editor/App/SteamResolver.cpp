#include "Editor/App/SteamResolver.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace editor {
namespace fs = std::filesystem;

namespace {
#ifdef _WIN32
fs::path registryPath(HKEY hive, const wchar_t* name, DWORD view = 0) {
  constexpr auto* key = LR"(Software\Valve\Steam)";
  const DWORD flags = RRF_RT_REG_SZ | view;
  DWORD bytes{};

  if (RegGetValueW(hive, key, name, flags, nullptr, nullptr, &bytes) != ERROR_SUCCESS || bytes < sizeof(wchar_t) || bytes > 65536 || bytes % sizeof(wchar_t) != 0) {
    return {};
  }

  std::wstring path(bytes / sizeof(wchar_t), L'\0');
  if (RegGetValueW(hive, key, name, flags, nullptr, path.data(), &bytes) != ERROR_SUCCESS) {
    return {};
  }

  return path.c_str();
}
#else
fs::path environmentPath(const char* key) {
  // Startup discovery only reads the environment and immediately copies the value.
  const auto* value = std::getenv(key); // NOLINT(concurrency-mt-unsafe)
  return value != nullptr ? value : "";
}
#endif

std::vector<fs::path> defaultRoots() {
#ifdef _WIN32
  std::vector<fs::path> roots{registryPath(HKEY_CURRENT_USER, L"SteamPath"), registryPath(HKEY_LOCAL_MACHINE, L"InstallPath", RRF_SUBKEY_WOW6432KEY), registryPath(HKEY_LOCAL_MACHINE, L"InstallPath")};

  for (const auto* key : {L"ProgramFiles(x86)", L"ProgramFiles"}) {
    if (const auto* folder = _wgetenv(key)) {
      roots.emplace_back(fs::path(folder) / "Steam");
    }
  }
#else
  std::vector<fs::path> roots;
  const auto home = environmentPath("HOME");

#ifdef __APPLE__
  roots.emplace_back(home / "Library/Application Support/Steam");
#else
  if (const auto data = environmentPath("XDG_DATA_HOME"); data.is_absolute()) {
    roots.emplace_back(data / "Steam");
  }

  for (const auto* folder : {
           ".local/share/Steam",
           ".steam/steam",
           ".steam/root",
           ".steam/debian-installation",
           ".var/app/com.valvesoftware.Steam/data/Steam",
           ".var/app/com.valvesoftware.Steam/.local/share/Steam",
           ".var/app/com.valvesoftware.Steam/.steam/steam",
           "snap/steam/common/.local/share/Steam",
       }) {
    roots.emplace_back(home / folder);
  }
#endif
#endif

  return roots;
}

// Steam stores UTF-8 even when the system code page differs.
fs::path decodePath(std::string_view text) {
  if (text.empty() || text.find_first_of("\r\n\0", 0, 3) != std::string_view::npos) {
    return {};
  }

#ifdef _WIN32
  if (text.size() > 131072) {
    return {};
  }

  const auto bytes = static_cast<int>(text.size());
  std::wstring wide(text.size(), L'\0');
  const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, wide.data(), bytes);

  if (count <= 0) {
    return {};
  }

  wide.resize(count);
  return wide;
#else
  return {text};
#endif
}

std::optional<std::uint32_t> number(std::string_view text) {
  std::uint32_t value{};
  if (text.empty()) {
    return std::nullopt;
  }

  const auto* begin = text.data();
  const auto* end = begin + text.size();
  const auto parsed = std::from_chars(begin, end, value);

  if (parsed.ec != std::errc{} || parsed.ptr != end) {
    return std::nullopt;
  }

  return value;
}

// Steam's text KeyValues files can put any number of keys and braces on a line.
// Track the enclosing keys so nested app metadata cannot be mistaken for paths.
class KeyValues {
public:
  explicit KeyValues(std::string_view text)
  : m_text(text) {
    if (m_text.starts_with("\xef\xbb\xbf")) {
      m_text.remove_prefix(3);
    }
  }

  bool read(auto visit) {
    std::vector<std::string> groups;

    while (skipSpace()) {
      if (take('}')) {
        if (groups.empty()) {
          return false;
        }

        groups.pop_back();
        continue;
      }

      std::string key;
      if (!token(key) || key.empty() || !skipSpace()) {
        return false;
      }

      for (char& letter : key) {
        if (letter >= 'A' && letter <= 'Z') {
          letter = static_cast<char>(letter + ('a' - 'A'));
        }
      }

      if (take('{')) {
        if (groups.size() >= 32) {
          return false;
        }

        groups.push_back(std::move(key));
        continue;
      }

      std::string value;
      if (!token(value)) {
        return false;
      }

      visit(groups, key, value);
    }

    return groups.empty();
  }

private:
  std::string_view m_text;

  bool take(char ch) {
    if (!m_text.starts_with(ch)) {
      return false;
    }

    m_text.remove_prefix(1);
    return true;
  }

  bool skipSpace() {
    while (!m_text.empty()) {
      const auto start = m_text.find_first_not_of(" \t\r\n");
      if (start == std::string_view::npos) {
        return false;
      }

      m_text.remove_prefix(start);
      if (!m_text.starts_with("//")) {
        return true;
      }

      const auto end = m_text.find_first_of("\r\n");
      if (end == std::string_view::npos) {
        return false;
      }

      m_text.remove_prefix(end);
    }

    return false;
  }

  bool token(std::string& text) {
    if (!take('"')) {
      const auto end = m_text.find_first_of("\"{} \t\r\n");
      text = m_text.substr(0, end);
      m_text.remove_prefix(text.size());
      return !text.empty();
    }

    while (!m_text.empty()) {
      if (take('"')) {
        return true;
      }

      if (m_text.starts_with("\\\\") || m_text.starts_with("\\\"")) {
        m_text.remove_prefix(1);
      }

      text += m_text.front();
      m_text.remove_prefix(1);
    }

    return false;
  }
};

bool readFile(const fs::path& file, auto visit) {
  std::error_code ec;
  if (!fs::is_regular_file(file, ec)) {
    return false;
  }

  constexpr std::uintmax_t maxBytes = 8ULL * 1024 * 1024;
  const auto size = fs::file_size(file, ec);

  if (ec || size == 0 || size > maxBytes) {
    return false;
  }

  std::ifstream input(file, std::ios::binary);
  std::string data(static_cast<std::size_t>(size), '\0');

  if (!input.read(data.data(), static_cast<std::streamsize>(size)) || data.contains('\0')) {
    return false;
  }

  return KeyValues(data).read(visit);
}

std::vector<fs::path> libraryFolders(const fs::path& file) {
  std::vector<fs::path> folders;
  const bool valid = readFile(file, [&](const auto& groups, std::string_view key, std::string_view value) {
    if (groups.empty() || groups.front() != "libraryfolders") {
      return;
    }

    // Older clients stored "<index>" "<path>" instead of a group with a path key.
    if ((groups.size() == 1 && number(key)) || (groups.size() == 2 && number(groups.back()) && key == "path")) {
      folders.push_back(decodePath(value));
    }
  });

  if (!valid) {
    folders.clear();
  }

  return folders;
}

fs::path appsFolder(const fs::path& root) {
  std::error_code ec;

  if (!root.is_absolute()) {
    return {};
  }

  for (const auto* name : {"steamapps", "SteamApps"}) {
    const auto folder = root / name;
    if (fs::is_directory(folder, ec)) {
      return fs::canonical(folder, ec);
    }
  }

  return {};
}

fs::path installFolder(const fs::path& library, std::string_view folder) {
  // Manifest install directories are folder names relative to steamapps/common.
  if (folder.empty() || folder == "." || folder == ".." || folder.find_first_of("/\\:") != std::string_view::npos) {
    return {};
  }

  const auto name = decodePath(folder);
  if (name.empty()) {
    return {};
  }

  const auto path = library / "common" / name;
  std::error_code ec;
  return fs::is_directory(path, ec) ? path : fs::path{};
}

fs::path manifestPath(const fs::path& library, std::uint32_t appId) {
  return library / ("appmanifest_" + std::to_string(appId) + ".acf");
}

std::optional<SteamResolver::App> readApp(const fs::path& library, std::uint32_t appId) {
  SteamResolver::App app;
  std::string folder;
  bool installed = true;

  const bool valid = readFile(manifestPath(library, appId), [&](const auto& groups, std::string_view key, std::string_view value) {
    if (groups.size() != 1 || groups.front() != "appstate") {
      return;
    }

    if (key == "appid") {
      app.id = number(value).value_or(0);
    } else if (key == "name") {
      app.name = value;
    } else if (key == "installdir") {
      folder = value;
    } else if (key == "stateflags") {
      constexpr std::uint32_t fullyInstalled = 4;
      installed = (number(value).value_or(0) & fullyInstalled) != 0;
    }
  });

  if (!valid || !installed || app.id != appId) {
    return std::nullopt;
  }

  app.directory = installFolder(library, folder);
  if (app.directory.empty()) {
    return std::nullopt;
  }

  return app;
}

std::uint32_t manifestId(const fs::path& path) {
  constexpr std::string_view prefix = "appmanifest_";
  constexpr std::string_view suffix = ".acf";
  const auto bytes = path.filename().u8string();
  const std::string name(bytes.begin(), bytes.end());

  if (!name.starts_with(prefix) || !name.ends_with(suffix)) {
    return 0;
  }

  return number(std::string_view(name).substr(prefix.size(), name.size() - prefix.size() - suffix.size())).value_or(0);
}
} // namespace

SteamResolver::SteamResolver()
: SteamResolver(defaultRoots()) {}

SteamResolver::SteamResolver(const std::vector<fs::path>& roots) {
  const auto add = [this](const fs::path& folder) {
    if (!folder.empty() && std::ranges::find(m_libraries, folder) == m_libraries.end()) {
      m_libraries.push_back(folder);
    }
  };

  std::vector<fs::path> visited;

  for (const auto& root : roots) {
    if (!root.is_absolute()) {
      continue;
    }

    std::error_code ec;
    const auto client = fs::canonical(root, ec);
    if (ec || std::ranges::find(visited, client) != visited.end()) {
      continue;
    }

    visited.push_back(client);
    const auto primary = appsFolder(client);
    add(primary);

    auto file = primary / "libraryfolders.vdf";
    if (primary.empty() || !fs::is_regular_file(file, ec)) {
      file = client / "config/libraryfolders.vdf";
    }

    for (const auto& folder : libraryFolders(file)) {
      add(appsFolder(folder));
    }
  }
}

fs::path SteamResolver::installPath(std::uint32_t appId, std::string_view fallback) const {
  if (appId == 0) {
    return {};
  }

  for (const auto& library : m_libraries) {
    if (const auto app = readApp(library, appId)) {
      return app->directory;
    }
  }

  if (!fallback.empty()) {
    for (const auto& library : m_libraries) {
      // A leftover directory must not resurrect a rejected manifest.
      std::error_code ec;
      if (fs::exists(manifestPath(library, appId), ec) || ec) {
        continue;
      }

      const auto path = installFolder(library, fallback);
      if (!path.empty()) {
        return path;
      }
    }
  }

  return {};
}

std::vector<SteamResolver::App> SteamResolver::installedApps() const {
  std::map<std::uint32_t, App> apps;

  for (const auto& library : m_libraries) {
    std::error_code ec;
    fs::directory_iterator entry(library, ec);

    while (!ec && entry != fs::directory_iterator{}) {
      const auto appId = manifestId(entry->path());
      if (appId != 0 && !apps.contains(appId)) {
        if (auto app = readApp(library, appId)) {
          apps.emplace(appId, std::move(*app));
        }
      }

      entry.increment(ec);
    }
  }

  std::vector<App> result;
  result.reserve(apps.size());

  for (auto& [id, app] : apps) {
    result.push_back(std::move(app));
  }

  return result;
}
} // namespace editor
