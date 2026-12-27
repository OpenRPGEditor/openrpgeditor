#ifndef ORE_NWJS_RUNTIME_HPP
#define ORE_NWJS_RUNTIME_HPP

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
class Process;
}

namespace editor {
class NWJSRuntime final {
public:
  enum class Test : std::uint8_t {
    Game,
    Battle,
  };

  enum class Start : std::uint8_t {
    Started,
    Missing,
    Failed,
  };

  struct Sources {
    std::string environment;
    std::vector<std::filesystem::path> paths;
    std::filesystem::path versions;
    std::filesystem::path makerMV;
    std::filesystem::path makerMZ;
    std::filesystem::path system;
  };

  struct Installation {
    std::string label;
    std::string executable;
    std::string version;
  };

  // Opening the manager may inspect Steam and the old ORE installation
  // directory. Normal launches only consult the selected path and environment.
  [[nodiscard]] static Sources sources();
  [[nodiscard]] static std::string_view platformId() noexcept;
  [[nodiscard]] static std::string_view architectureId() noexcept;
  [[nodiscard]] static std::string_view executableName() noexcept;
  [[nodiscard]] static Start start(glacier::Process& process, const std::filesystem::path& directory, std::string_view saved, Test test, std::uint16_t port = 9222);
  [[nodiscard]] static std::vector<Installation> discover(const Sources& locations);
  [[nodiscard]] static std::string resolve(std::string_view saved, const Sources* sources = nullptr);
  [[nodiscard]] static std::string pathText(const std::filesystem::path& path);
};
} // namespace editor

#endif
