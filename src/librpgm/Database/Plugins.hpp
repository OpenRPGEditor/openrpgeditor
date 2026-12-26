#ifndef RPGM_DATABASE_PLUGINS_HPP
#define RPGM_DATABASE_PLUGINS_HPP

#include <filesystem>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct Plugin {
  // These names are required by nlohmann ADL.
  // NOLINTNEXTLINE(readability-identifier-naming)
  friend void to_json(nlohmann::ordered_json& to, const Plugin& plugin);
  // NOLINTNEXTLINE(readability-identifier-naming)
  friend void from_json(const nlohmann::ordered_json& from, Plugin& plugin);

  std::string name;
  bool status{true};
  std::string description;
  std::vector<std::pair<std::string, std::string>> parameters;
  nlohmann::ordered_json extra = nlohmann::ordered_json::object();
};

// The enabled engine plugins, in RPG Maker's execution order. PluginHeader
// reads the per-script parameters and commands used by the editor.
struct Plugins {
  [[nodiscard]] static Plugins load(const std::filesystem::path& path);
  [[nodiscard]] bool serialize(const std::filesystem::path& path) const;

  [[nodiscard]] bool valid() const noexcept {
    return m_valid;
  }

  std::vector<Plugin> plugins;

private:
  bool m_valid{true};
  std::filesystem::path m_path;
  mutable std::optional<std::string> m_source;
};

#endif
