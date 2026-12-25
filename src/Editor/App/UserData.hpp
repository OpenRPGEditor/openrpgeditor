#pragma once
#include <cstdlib>
#include <filesystem>

namespace editor {
inline std::filesystem::path userDataDirectory() {
  std::filesystem::path root;
#if defined(_WIN32)
  if (const auto* appData = _wgetenv(L"APPDATA")) {
    root = appData;
  }
#elif defined(__APPLE__)
  if (const auto* home = std::getenv("HOME")) {
    root = std::filesystem::path(home) / "Library/Application Support";
  }
#else
  if (const auto* data = std::getenv("XDG_DATA_HOME"); data && *data) {
    root = std::filesystem::path(data);
  }

  if (!root.is_absolute()) {
    if (const auto* home = std::getenv("HOME")) {
      root = std::filesystem::path(home) / ".local/share";
    }
  }
#endif
  if (!root.is_absolute()) {
    return {};
  }

  // Keep the original spelling of the organization ID.
  return root / "io.gitgud.antidote.openrgpeditor" / "OpenRPGEditor";
}

} // namespace editor
