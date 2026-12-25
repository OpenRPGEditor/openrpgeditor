#pragma once

#include <nlohmann/json_fwd.hpp>

#include <compare>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

/**
 * A plugin's version, major.minor.patch. Missing parts are 0, so "1.2" is 1.2.0.
 */
struct Version {
  int major{0};
  int minor{0};
  int patch{0};

  static std::optional<Version> parse(std::string_view text);
  [[nodiscard]] std::string toString() const;
  auto operator<=>(const Version&) const = default;
};

/**
 * The versions of a dependency a plugin accepts. Comparators separated by spaces must all match:
 *
 *   *, or nothing   any version
 *   1.2.3           exactly 1.2.3 (=1.2.3 too)
 *   >=1.2 <2        at least 1.2, below 2.0
 *   ^1.2            1.2 or later, before the next major version
 *   ~1.2            1.2 or later, before the next minor version
 */
class VersionRange {
public:
  static std::optional<VersionRange> parse(std::string_view text);

  [[nodiscard]] bool contains(const Version& version) const;

  [[nodiscard]] const std::string& text() const {
    return m_text;
  }

private:
  enum class Op {
    Equal,
    Less,
    LessEqual,
    Greater,
    GreaterEqual
  };

  struct Comparator {
    Op op;
    Version version;
  };

  std::vector<Comparator> m_comparators;
  std::string m_text{"*"};
};

/**
 * A plugin another plugin needs. In meta.json, either the identifier on its own, any version, as the editor reads it
 * today:
 *
 *   "dependencies": ["ore.monsterkit"]
 *
 * or with the versions it accepts, and whether the plugin can do without it:
 *
 *   "dependencies": [
 *     "ore.monsterkit >=1.1 <2",
 *     { "identifier": "ore.weatherfx", "version": "^1.0", "optional": true }
 *   ]
 *
 * An optional dependency is linked if it's installed, enabled and in range. The plugin finds out with #if on the
 * word HAS_<IDENTIFIER>, e.g. #if HAS_ORE_WEATHERFX.
 */
struct PluginDependency {
  std::string identifier;
  VersionRange range;
  bool optional{false};
};

/**
 * A plugin's meta.json: who made it, what it's called, its version, what kind of plugin it is and what it depends on.
 * The main script is src/<main-script>.as in the plugin's folder, its compiled copy bin/<main-script>.plug.
 */
struct PluginInfo {
  enum class Type {
    // Has a class that extends EditorPlugin, which the editor creates and calls
    Plugin,
    // Only code for other plugins to link against: its shared types and functions, and its [export] functions
    Library,
  };

  std::string name;
  std::string author;
  std::string email;
  std::string identifier;
  std::string license;
  std::string description;
  // Load the plugin from its compiled copy in bin/ when it can be, and save one when it's built
  bool compiled{false};
  std::string dateCreated;
  std::string lastModified;
  std::string mainScript{"main"};
  Version version;
  Type type{Type::Plugin};
  std::vector<PluginDependency> dependencies;

  // The plugin's files, besides meta.json: absolute path -> path in the plugin's folder
  std::unordered_map<std::filesystem::path, std::filesystem::path> files;

  [[nodiscard]] std::filesystem::path mainScriptPath(const std::filesystem::path& pluginDir) const;
  // Its compiled copy, bin/<main-script>.plug, as the editor names it
  [[nodiscard]] std::filesystem::path bytecodePath(const std::filesystem::path& pluginDir) const;

  // New callers should use parse to report malformed metadata to the user.
  [[nodiscard]] static std::optional<PluginInfo> parse(const nlohmann::ordered_json& json, std::string& error);
  // Legacy conversion leaves the identifier empty on failure.
  static PluginInfo fromJson(const nlohmann::ordered_json& json);
  friend void to_json(nlohmann::ordered_json& json, const PluginInfo& info);

  friend void from_json(const nlohmann::ordered_json& json, PluginInfo& info) {
    info = fromJson(json);
  }
};

/**
 * The preprocessor word that tells a plugin an optional dependency is linked: HAS_ and the identifier in capitals,
 * anything but letters and digits made an underscore.
 */
std::string availabilityWord(std::string_view identifier);
