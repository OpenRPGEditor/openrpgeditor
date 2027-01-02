#include "Database/ISettingsManager.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Utils/AtomicFile.hpp"

#include <charconv>
#include <nlohmann/json.hpp>

namespace {
namespace fs = std::filesystem;
using SettingsJson = nlohmann::ordered_json;

bool readSettings(const fs::path& path, std::optional<std::string>& bytes, SettingsJson& data) {
  if (path.empty()) {
    return false;
  }

  std::error_code ec;
  if (!path.parent_path().empty()) {
    const auto type = fs::symlink_status(path.parent_path(), ec).type();
    if (type == fs::file_type::not_found) {
      return true;
    }

    if (ec || type != fs::file_type::directory) {
      return false;
    }
  }

  const auto type = fs::symlink_status(path, ec).type();
  if (type == fs::file_type::not_found) {
    return true;
  }

  if (ec || type != fs::file_type::regular) {
    return false;
  }

  rpgm::JsonTransaction input;
  if (!input.read(path, [](const auto& value) {
        return value.is_object();
      })) {
    return false;
  }

  bytes = input.takeSource();
  data = input.value();
  return true;
}

fs::path workspaceFile(const fs::path& project) {
  if (project.empty()) {
    return {};
  }

  std::error_code ec;
  const auto status = fs::status(project, ec);
  if (ec || (!fs::is_directory(status) && !fs::is_regular_file(status))) {
    return {};
  }

  const auto root = fs::canonical(fs::is_directory(status) ? project : fs::absolute(project, ec).parent_path(), ec);
  return ec ? fs::path{} : root / ".ore" / "transient.json";
}
} // namespace

bool rpgm::SettingsFile::read(const fs::path& file, SettingsJson& settings) {
  m_original.reset();
  m_file = file;
  settings = SettingsJson::object();
  m_valid = readSettings(file, m_original, settings);
  return m_valid;
}

bool rpgm::SettingsFile::write(const fs::path& file, const SettingsJson& settings) {
  if (!m_original && file.filename() == "transient.json" && file.parent_path().filename() == ".ore" && !rpgm::projectExtensionsEnabled(file.parent_path().parent_path())) {
    return false;
  }

  if (!settings.is_object() || file.empty() || (!m_file.empty() && !matches(file))) {
    return false;
  }

  std::optional<std::string> current;
  auto disk = SettingsJson::object();
  if (!readSettings(file, current, disk) || current != m_original) {
    return false;
  }

  if (current && settings == disk) {
    return true;
  }

  auto bytes = settings.dump(rpgm::jsonIndent(file), ' ', false, SettingsJson::error_handler_t::replace) + "\n";
  rpgm::AtomicFile output(file);
  if (SettingsJson::parse(bytes, nullptr, false) != settings || !output.stage(bytes)) {
    return false;
  }

  current.reset();
  if (!readSettings(file, current, disk) || current != m_original || !output.commit(m_original ? rpgm::AtomicFile::Mode::Replace : rpgm::AtomicFile::Mode::Create)) {
    return false;
  }

  m_original = std::move(bytes);
  m_file = file;
  m_valid = true;
  return true;
}

void ISettingsManager::clear() {
  m_settings = SettingsJson::object();
  m_dirty = false;
  m_source = {};
}

bool ISettingsManager::load(const fs::path& file) {
  clear();
  return m_source.read(file, m_settings) && m_source.existed();
}

bool ISettingsManager::save(const fs::path& file) {
  if (!m_dirty) {
    return m_source.matches(file);
  }

  if (!saveForce(file)) {
    return false;
  }

  m_dirty = false;
  return true;
}

bool ISettingsManager::saveForce(const fs::path& file) const {
  return m_source.write(file, m_settings);
}

void ISettingsManager::merge(const nlohmann::ordered_json& overrideJson) {
  if (!overrideJson.is_object()) {
    return;
  }

  mergeRecursive(m_settings, overrideJson);
  m_dirty = true;
}

bool ISettingsManager::loadMerged(const std::filesystem::path& defaultFile, const std::filesystem::path& userFile) {
  clear();
  rpgm::SettingsFile defaults;
  SettingsJson base, user;
  if (!defaults.read(defaultFile, base) || !defaults.existed() || !m_source.read(userFile, user) || !m_source.existed()) {
    clear();
    return false;
  }

  m_settings = std::move(base);
  mergeRecursive(m_settings, user);
  return true;
}

std::vector<ISettingsManager::PathSegment> ISettingsManager::parsePath(const std::string& path) {
  std::vector<PathSegment> segments;
  std::string token;

  auto flushToken = [&]() {
    if (!token.empty()) {
      size_t index{};
      const auto end = token.data() + token.size();
      const auto [ptr, error] = std::from_chars(token.data(), end, index);
      if (error == std::errc{} && ptr == end) {
        segments.push_back({{}, index, true});
      } else {
        segments.push_back({token, 0, false});
      }

      token.clear();
    }
  };

  for (const char c : path) {
    if (c == '/') {
      flushToken();
    } else {
      token += c;
    }
  }

  flushToken();
  return segments;
}

const nlohmann::ordered_json* ISettingsManager::jsonAtPath(const std::string& path) const {
  const auto segments = parsePath(path);
  const nlohmann::ordered_json* current = &m_settings;
  for (const auto& [key, index, isIndex] : segments) {
    if (isIndex) {
      if (!current->is_array() || index >= current->size()) {
        return nullptr;
      }

      current = &(*current)[index];
    } else {
      if (!current->is_object() || !current->contains(key)) {
        return nullptr;
      }

      current = &(*current)[key];
    }
  }

  return current;
}

void ISettingsManager::mergeRecursive(nlohmann::ordered_json& base, const nlohmann::ordered_json& overrideJson) {
  if (!base.is_object() || !overrideJson.is_object()) {
    base = overrideJson;
    return;
  }

  for (auto it = overrideJson.begin(); it != overrideJson.end(); ++it) {
    if (const std::string& key = it.key(); base.contains(key)) {
      mergeRecursive(base[key], it.value());
    } else {
      base[key] = it.value();
    }
  }
}

size_t ISettingsManager::getArraySize(const std::string& path) const {
  const nlohmann::ordered_json* arrNode = jsonAtPath(path);
  if (!arrNode || !arrNode->is_array()) {
    return 0;
  }

  return arrNode->size();
}

TransientSettingsManager& TransientSettingsManager::instance() {
  static TransientSettingsManager instance;
  return instance;
}

bool TransientSettingsManager::loadProject(const fs::path& project) {
  clear();
  const auto file = workspaceFile(project);
  if (file.empty()) {
    return false;
  }

  if (load(file)) {
    return true;
  }

  return m_source.matches(file) && !m_source.existed();
}

bool TransientSettingsManager::canSaveProject(const fs::path& project) const {
  const auto file = workspaceFile(project);
  return m_source.matches(file) && (m_source.existed() || rpgm::projectExtensionsEnabled(project));
}

bool TransientSettingsManager::saveProject(const fs::path& project) {
  if (!canSaveProject(project)) {
    return false;
  }

  if (!isDirty()) {
    return true;
  }

  const auto file = workspaceFile(project);
  std::error_code ec;
  if (!m_source.existed()) {
    fs::create_directory(file.parent_path(), ec);
  }

  return !ec && save(file);
}
