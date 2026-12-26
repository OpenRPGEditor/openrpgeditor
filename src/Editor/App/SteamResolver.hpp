#ifndef ORE_EDITOR_APP_STEAM_RESOLVER_HPP
#define ORE_EDITOR_APP_STEAM_RESOLVER_HPP

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class SteamResolver final {
public:
  struct App {
    std::uint32_t id{};
    std::string name;
    std::filesystem::path directory;
  };

  SteamResolver();

  // Supplying roots disables system discovery, even for an empty list.
  explicit SteamResolver(const std::vector<std::filesystem::path>& roots);

  // Check all manifests before trying the conventional folder of an older installation.
  [[nodiscard]] std::filesystem::path installPath(std::uint32_t appId, std::string_view fallback = {}) const;

  // Manifest-backed installations in app ID order. The first library wins ties.
  [[nodiscard]] std::vector<App> installedApps() const;

private:
  std::vector<std::filesystem::path> m_libraries;
};
} // namespace editor

#endif
