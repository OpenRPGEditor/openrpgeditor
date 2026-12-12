#include "Editor/Scripting/Plugins/PluginInfo.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <charconv>
#include <format>
#include <ranges>
#include <stdexcept>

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

std::string Version::toString() const { return std::format("{}.{}.{}", major, minor, patch); }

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
      const Version upper = token[0] == '^' && version->major > 0 ? Version{version->major + 1, 0, 0} : Version{version->major, version->minor + 1, 0};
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
PluginDependency parseDependency(const nlohmann::ordered_json& json) {
  PluginDependency dependency;
  std::string rangeText;
  if (json.is_string()) {
    // "identifier" or "identifier <range>"
    const std::string text = json.get<std::string>();
    const size_t space = text.find(' ');
    dependency.identifier = text.substr(0, space);
    rangeText = space == std::string::npos ? "" : text.substr(space + 1);
  } else if (json.is_object()) {
    dependency.identifier = json.value("identifier", "");
    rangeText = json.value("version", "");
    dependency.optional = json.value("optional", false);
  } else {
    throw std::runtime_error("a dependency must be an identifier or an object");
  }
  if (dependency.identifier.empty()) {
    throw std::runtime_error("a dependency has no identifier");
  }
  const auto range = VersionRange::parse(rangeText);
  if (!range) {
    throw std::runtime_error(std::format("dependency {} has an invalid version range \"{}\"", dependency.identifier, rangeText));
  }
  dependency.range = *range;
  return dependency;
}
} // namespace

PluginInfo PluginInfo::fromJson(const nlohmann::ordered_json& json) {
  PluginInfo info;
  info.name = json.value("name", info.name);
  info.author = json.value("author", info.author);
  info.email = json.value("email", info.email);
  info.identifier = json.value("identifier", info.identifier);
  info.license = json.value("license", info.license);
  info.description = json.value("description", info.description);
  info.compiled = json.value("compiled", info.compiled);
  info.dateCreated = json.value("created", info.dateCreated);
  info.lastModified = json.value("last-modified", info.lastModified);
  info.mainScript = json.value("main-script", info.mainScript);

  if (info.identifier.empty()) {
    throw std::runtime_error("\"identifier\" is missing");
  }
  if (info.name.empty()) {
    info.name = info.identifier;
  }
  const std::string versionText = json.value("version", "0.0.0");
  const auto version = Version::parse(versionText);
  if (!version) {
    throw std::runtime_error(std::format("\"version\" \"{}\" isn't major.minor.patch", versionText));
  }
  info.version = *version;

  const std::string type = json.value("type", "plugin");
  if (type == "plugin") {
    info.type = Type::Plugin;
  } else if (type == "library") {
    info.type = Type::Library;
  } else {
    throw std::runtime_error(std::format("\"type\" is \"{}\", not \"plugin\" or \"library\"", type));
  }

  if (json.contains("dependencies")) {
    if (!json["dependencies"].is_array()) {
      throw std::runtime_error("\"dependencies\" must be a list");
    }
    for (const auto& dependency : json["dependencies"]) {
      info.dependencies.push_back(parseDependency(dependency));
    }
  }
  return info;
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
