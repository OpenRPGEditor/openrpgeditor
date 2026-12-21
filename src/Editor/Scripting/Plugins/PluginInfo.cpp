#include "Editor/Scripting/Plugins/PluginInfo.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <charconv>
#include <format>
#include <limits>
#include <ranges>

std::optional<Version> Version::parse(std::string_view text) {
  Version version;
  int* parts[] = {&version.major, &version.minor, &version.patch};
  size_t part = 0;
  while (!text.empty()) {
    if (part == 3) {
      return std::nullopt;
    }

    const size_t dot = text.find('.');
    const std::string_view number = text.substr(0, dot);
    const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), *parts[part]);
    if (number.empty() || error != std::errc{} || end != number.data() + number.size() || *parts[part] < 0) {
      return std::nullopt;
    }

    ++part;
    if (dot == std::string_view::npos) {
      break;
    }

    text.remove_prefix(dot + 1);
    if (text.empty()) {
      return std::nullopt;
    }
  }

  if (part == 0) {
    return std::nullopt;
  }

  return version;
}

std::string Version::toString() const {
  return std::format("{}.{}.{}", major, minor, patch);
}

std::optional<VersionRange> VersionRange::parse(std::string_view text) {
  VersionRange range;
  range.m_text = std::string(text);
  if (range.m_text.empty()) {
    range.m_text = "*";
  }

  for (const auto word : text | std::views::split(' ')) {
    std::string_view token(word.begin(), word.end());
    if (token.empty() || token == "*") {
      continue;
    }

    // ^ and ~ are a lower bound and an upper bound
    if (token[0] == '^' || token[0] == '~') {
      const auto version = Version::parse(token.substr(1));
      if (!version) {
        return std::nullopt;
      }

      // ^0.x stays within its minor version, as 0.x versions break compatibility in minor releases
      const bool major = token[0] == '^' && version->major > 0;
      if ((major ? version->major : version->minor) == std::numeric_limits<int>::max()) {
        return std::nullopt;
      }

      const Version upper = major ? Version{version->major + 1, 0, 0} : Version{version->major, version->minor + 1, 0};
      range.m_comparators.push_back({Op::GreaterEqual, *version});
      range.m_comparators.push_back({Op::Less, upper});
      continue;
    }

    Op op = Op::Equal;
    if (token.starts_with(">=")) {
      op = Op::GreaterEqual;
      token.remove_prefix(2);
    } else if (token.starts_with("<=")) {
      op = Op::LessEqual;
      token.remove_prefix(2);
    } else if (token.starts_with('>')) {
      op = Op::Greater;
      token.remove_prefix(1);
    } else if (token.starts_with('<')) {
      op = Op::Less;
      token.remove_prefix(1);
    } else if (token.starts_with('=')) {
      token.remove_prefix(1);
    }

    const auto version = Version::parse(token);
    if (!version) {
      return std::nullopt;
    }

    range.m_comparators.push_back({op, *version});
  }

  return range;
}

bool VersionRange::contains(const Version& version) const {
  return std::ranges::all_of(m_comparators, [&](const Comparator& c) {
    switch (c.op) {
    case Op::Equal:
      return version == c.version;
    case Op::Less:
      return version < c.version;
    case Op::LessEqual:
      return version <= c.version;
    case Op::Greater:
      return version > c.version;
    case Op::GreaterEqual:
      return version >= c.version;
    }

    return false;
  });
}

std::filesystem::path PluginInfo::mainScriptPath(const std::filesystem::path& pluginDir) const {
  std::filesystem::path script = mainScript;
  script.replace_extension("as");
  return pluginDir / "src" / script;
}

std::filesystem::path PluginInfo::bytecodePath(const std::filesystem::path& pluginDir) const {
  std::filesystem::path binary = mainScript;
  binary.replace_extension("plug");
  return pluginDir / "bin" / binary;
}

namespace {
using Json = nlohmann::ordered_json;

bool stringField(const Json& object, const char* key, std::string& result) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return true;
  }

  if (!it->is_string()) {
    return false;
  }

  result = it->get<std::string>();
  return true;
}

bool boolField(const Json& object, const char* key, bool& result) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return true;
  }

  if (!it->is_boolean()) {
    return false;
  }

  result = it->get<bool>();
  return true;
}

bool parseDependency(const Json& json, PluginDependency& dependency, std::string& error) {
  std::string rangeText;
  if (json.is_string()) {
    const auto& text = json.get_ref<const std::string&>();
    const size_t space = text.find(' ');
    dependency.identifier = text.substr(0, space);
    rangeText = space == std::string::npos ? "" : text.substr(space + 1);
  } else if (!json.is_object() || !stringField(json, "identifier", dependency.identifier) || !stringField(json, "version", rangeText) || !boolField(json, "optional", dependency.optional)) {
    error = "Invalid dependency entry";
    return false;
  }

  if (dependency.identifier.empty()) {
    error = "A dependency has no identifier";
    return false;
  }

  const auto range = VersionRange::parse(rangeText);
  if (!range) {
    error = std::format("Dependency {} has an invalid version range '{}'", dependency.identifier, rangeText);
    return false;
  }

  dependency.range = *range;
  return true;
}
} // namespace

std::optional<PluginInfo> PluginInfo::parse(const Json& json, std::string& error) {
  error.clear();
  PluginInfo info;
  std::string versionText = "0.0.0";
  std::string type = "plugin";
  if (!json.is_object() || !stringField(json, "name", info.name) || !stringField(json, "author", info.author) || !stringField(json, "email", info.email) ||
      !stringField(json, "identifier", info.identifier) || !stringField(json, "license", info.license) || !stringField(json, "description", info.description) ||
      !boolField(json, "compiled", info.compiled) || !stringField(json, "created", info.dateCreated) || !stringField(json, "last-modified", info.lastModified) ||
      !stringField(json, "main-script", info.mainScript) || !stringField(json, "version", versionText) || !stringField(json, "type", type)) {
    error = "Malformed plugin metadata";
    return std::nullopt;
  }

  if (info.identifier.empty()) {
    error = "Missing plugin identifier";
    return std::nullopt;
  }

  if (info.name.empty()) {
    info.name = info.identifier;
  }

  const auto version = Version::parse(versionText);
  if (!version) {
    error = std::format("Invalid plugin version '{}'", versionText);
    return std::nullopt;
  }

  info.version = *version;
  if (type == "library") {
    info.type = Type::Library;
  } else if (type != "plugin") {
    error = "Expected a plugin or library";
    return std::nullopt;
  }

  if (const auto it = json.find("dependencies"); it != json.end()) {
    if (!it->is_array()) {
      error = "Expected a list of dependencies";
      return std::nullopt;
    }

    for (const auto& dependency : *it) {
      if (!parseDependency(dependency, info.dependencies.emplace_back(), error)) {
        return std::nullopt;
      }
    }
  }

  return info;
}

PluginInfo PluginInfo::fromJson(const Json& json) {
  std::string error;
  return parse(json, error).value_or(PluginInfo{});
}

void to_json(nlohmann::ordered_json& json, const PluginInfo& info) {
  nlohmann::ordered_json dependencies = nlohmann::ordered_json::array();
  for (const PluginDependency& dependency : info.dependencies) {
    // As they're usually written: the identifier and range, or an object for an optional one
    if (dependency.optional) {
      dependencies.push_back({{"identifier", dependency.identifier}, {"version", dependency.range.text()}, {"optional", true}});
    } else if (dependency.range.text() == "*") {
      dependencies.push_back(dependency.identifier);
    } else {
      dependencies.push_back(std::format("{} {}", dependency.identifier, dependency.range.text()));
    }
  }

  json = {
      {"name", info.name},
      {"author", info.author},
      {"email", info.email},
      {"identifier", info.identifier},
      {"license", info.license},
      {"version", info.version.toString()},
      {"type", info.type == PluginInfo::Type::Library ? "library" : "plugin"},
      {"description", info.description},
      {"compiled", info.compiled},
      {"created", info.dateCreated},
      {"last-modified", info.lastModified},
      {"main-script", info.mainScript},
      {"dependencies", dependencies},
  };
}

std::string availabilityWord(std::string_view identifier) {
  std::string word = "HAS_";
  for (const char c : identifier) {
    word += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : '_';
  }

  return word;
}
