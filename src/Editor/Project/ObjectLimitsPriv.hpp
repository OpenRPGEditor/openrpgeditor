#ifndef ORE_EDITOR_PROJECT_OBJECT_LIMITS_PRIV_HPP
#define ORE_EDITOR_PROJECT_OBJECT_LIMITS_PRIV_HPP

#include "Database/Database.hpp"
#include "Database/ISettingsManager.hpp"
#include "Database/ProjectExtensions.hpp"
#include <cctype>
#include <filesystem>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
class ObjectLimits {
public:
  static constexpr int UNLIMITED = std::numeric_limits<int>::max() - 1;

  explicit ObjectLimits(const std::filesystem::path& data) {
    const auto root = data.parent_path();
    if (!rpgm::projectExtensionsEnabled(root)) {
      return;
    }

    nlohmann::ordered_json settings;
    if (const auto* database = Database::instance(); database != nullptr && database->basePath == root) {
      settings = database->config.serializeToJson();
    } else {
      // Detached editors have no loaded project. Never replace the config singleton.
      rpgm::SettingsFile source;
      if (!source.read(root / "oreconfig/config.json", settings)) {
        return;
      }
    }

    const auto limits = settings.find("objectLimits");
    if (limits != settings.end() && limits->is_object()) {
      m_limits = std::move(*limits);
    }
  }

  [[nodiscard]] int maximum(std::string_view kind, int fallback = UNLIMITED) const {
    const auto value = m_limits.find(kind);
    if (value == m_limits.end() || !value->is_number_integer() || *value < 1 || *value > UNLIMITED) {
      return fallback;
    }

    return value->get<int>();
  }

  [[nodiscard]] int records(std::string_view file) const {
    std::string key(file.substr(0, file.find('.')));
    if (key.empty()) {
      return UNLIMITED;
    }

    key.front() = static_cast<char>(std::tolower(static_cast<unsigned char>(key.front())));
    return maximum(key);
  }

private:
  nlohmann::ordered_json m_limits;
};
} // namespace editor

#endif
