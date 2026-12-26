#ifndef ORE_PACKAGE_RECOVERY_HPP
#define ORE_PACKAGE_RECOVERY_HPP

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DocumentSource.hpp"
#include "Database/PackageManifest.hpp"
#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace editor {
class PackageRecovery {
  using Documents = rpgm::DatabaseDocuments;
  using Json = nlohmann::ordered_json;

public:
  enum class Result : std::uint8_t {
    Saved,
    ProjectChanged,
    WriteFailed,
  };

  explicit PackageRecovery(const Documents& documents)
  : m_systemPath(documents.directory() / rpgm::files::SYSTEM)
  , m_system(documents.find(m_systemPath)) {}

  [[nodiscard]] bool open() {
    return m_package.open(m_systemPath.parent_path().parent_path() / "package.json");
  }

  [[nodiscard]] const ProjectFiles::PackageManifest& package() const {
    return m_package;
  }

  [[nodiscard]] Result confirm(const Documents* documents, std::string_view title, bool mz) {
    // A confirmation belongs to the exact project revision that opened the prompt.
    if (!m_system || documents == nullptr || documents->find(m_systemPath) != m_system) {
      return Result::ProjectChanged;
    }

    const auto& system = m_system->value();
    const auto gameTitle = system.find("gameTitle");
    if (gameTitle == system.end() || !gameTitle->is_string() || gameTitle->get_ref<const std::string&>() != title) {
      return Result::ProjectChanged;
    }

    if (!rpgm::matchesSource(m_systemPath, m_system->source())) {
      return Result::ProjectChanged;
    }

    const auto width = dimension(system, "screenWidth", DEFAULT_WIDTH);
    const auto height = dimension(system, "screenHeight", DEFAULT_HEIGHT);
    return m_package.regenerate(title, mz, width, height) ? Result::Saved : Result::WriteFailed;
  }

private:
  static constexpr int DEFAULT_WIDTH = 816;
  static constexpr int DEFAULT_HEIGHT = 624;
  static constexpr int MAX_DIMENSION = 32768;

  static int dimension(const Json& system, std::string_view key, int fallback) {
    const auto advanced = system.find("advanced");
    if (advanced == system.end() || !advanced->is_object()) {
      return fallback;
    }

    const auto value = advanced->find(key);
    if (value == advanced->end() || !value->is_number_integer() || *value <= 0 || *value > MAX_DIMENSION) {
      return fallback;
    }

    return value->get<int>();
  }

  std::filesystem::path m_systemPath;
  Documents::Input m_system;
  ProjectFiles::PackageManifest m_package;
};
} // namespace editor

#endif
