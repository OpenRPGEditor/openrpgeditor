#include "Database/ISettingsManager.hpp"
#include "Utils/Log.hpp"

#include <charconv>
#include <fstream>
#include <nlohmann/json.hpp>

// TODO: Clean this up and add proper logging.
bool ISettingsManager::load(const std::filesystem::path& filename) {
  std::ifstream f(filename);
  if (!f.is_open()) {
    return false;
  }
  auto settings = nlohmann::ordered_json::parse(f, nullptr, false);
  if (!settings.is_object()) {
    RPGM_WARN("Invalid settings in {}", filename.string());
    return false;
  }
  m_settings = std::move(settings);
  m_dirty = false;
  return true;
}

bool ISettingsManager::save(const std::filesystem::path& filename) {
  if (!m_dirty) {
    return true; // no change
  }
  std::ofstream f(filename);
  if (!f.is_open()) {
    return false;
  }
  f << m_settings.dump(4);
  if (!f.flush())
    return false;
  m_dirty = false;
  return true;
}

bool ISettingsManager::saveForce(const std::filesystem::path& filename) const {
  std::ofstream f(filename);
  if (!f.is_open())
    return false;
  f << m_settings.dump(4);
  if (!f.flush())
    return false;
  return true;
}

void ISettingsManager::merge(const nlohmann::ordered_json& overrideJson) {
  if (!overrideJson.is_object())
    return;
  mergeRecursive(m_settings, overrideJson);
  m_dirty = true;
}

bool ISettingsManager::loadMerged(const std::filesystem::path& defaultFile, const std::filesystem::path& userFile) {
  nlohmann::ordered_json defaults;
  nlohmann::ordered_json user;
  if (!readJson(defaultFile, defaults)) {
    return false;
  }
  if (!readJson(userFile, user)) {
    return false;
  }
  m_settings = defaults;
  mergeRecursive(m_settings, user);
  m_dirty = false;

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
      if (error == std::errc{} && ptr == end)
        segments.push_back({{}, index, true});
      else
        segments.push_back({token, 0, false});
      token.clear();
    }
  };

  for (const char c : path) {
    if (c == '/')
      flushToken();
    else
      token += c;
  }
  flushToken();
  return segments;
}

const nlohmann::ordered_json* ISettingsManager::jsonAtPath(const std::string& path) const {
  const auto segments = parsePath(path);
  const nlohmann::ordered_json* current = &m_settings;
  for (const auto& [key, index, isIndex] : segments) {
    if (isIndex) {
      if (!current->is_array() || index >= current->size())
        return nullptr;
      current = &(*current)[index];
    } else {
      if (!current->is_object() || !current->contains(key))
        return nullptr;
      current = &(*current)[key];
    }
  }
  return current;
}

bool ISettingsManager::readJson(const std::filesystem::path& file, nlohmann::ordered_json& out) {
  std::ifstream f(file);
  if (!f.is_open()) {
    out = nlohmann::ordered_json::object();
    return false;
  }
  auto data = nlohmann::ordered_json::parse(f, nullptr, false);
  if (!data.is_object()) {
    RPGM_WARN("Invalid settings in {}", file.string());
    return false;
  }
  out = std::move(data);
  return true;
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
  if (!arrNode || !arrNode->is_array())
    return 0;
  return arrNode->size();
}

TransientSettingsManager& TransientSettingsManager::instance() {
  static TransientSettingsManager instance;
  return instance;
}
