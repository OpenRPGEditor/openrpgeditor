#include "Database/ProjectConfig.hpp"
#include "Database/ProjectExtensions.hpp"

#include <limits>

ProjectConfig* ProjectConfig::m_instance = nullptr;

ProjectConfig::ProjectConfig() {
  m_instance = this;
}

ProjectConfig::~ProjectConfig() {
  if (m_instance == this) {
    m_instance = nullptr;
  }
}

void ProjectConfig::clear() {
  m_settings = nlohmann::ordered_json::object();
  mapStateList.clear();
  m_file = {};
  m_valid = true;
}

bool ProjectConfig::load(const std::filesystem::path& path) {
  clear();
  nlohmann::ordered_json data;
  if (!m_file.read(path, data)) {
    m_valid = false;
    return false;
  }

  return loadFromJson(data);
}

bool ProjectConfig::loadFromJson(const nlohmann::ordered_json& parser) {
  m_valid = false;
  mapStateList.clear();
  m_settings = nlohmann::ordered_json::object();
  if (!readStates(parser, mapStateList)) {
    return false;
  }

  m_settings = parser;
  m_valid = true;
  return true;
}

bool ProjectConfig::readStates(const nlohmann::ordered_json& parser, std::map<int, MapStateType>& result) {
  if (!parser.is_object()) {
    return false;
  }

  std::map<int, MapStateType> states;
  if (auto it = parser.find("mapStateList"); it != parser.end()) {
    if (!it->is_array()) {
      return false;
    }

    for (const auto& pair : *it) {
      if (!pair.is_array() || pair.size() != 2 || !pair[0].is_number_integer() || !pair[1].is_number_integer() || pair[0] < 0 || pair[0] > std::numeric_limits<int>::max() || pair[1] < 0 ||
          pair[1] > int(MapStateType::LowPriority)) {
        return false;
      }

      if (!states.emplace(pair[0].get<int>(), MapStateType(pair[1].get<int>())).second) {
        return false;
      }
    }
  }

  result = std::move(states);
  return true;
}

bool ProjectConfig::serialize(const std::filesystem::path& path) {
  if (!m_valid || path.parent_path().filename() != "oreconfig" || !rpgm::projectExtensionsEnabled(path.parent_path().parent_path())) {
    return false;
  }

  for (const auto& [id, state] : mapStateList) {
    if (id < 0 || state < MapStateType::None || state > MapStateType::LowPriority) {
      return false;
    }
  }

  return m_file.write(path, serializeToJson());
}

nlohmann::ordered_json ProjectConfig::serializeToJson() const {
  auto result = m_settings;
  if (result.contains("mapStateList") || !mapStateList.empty()) {
    result["mapStateList"] = mapStateList;
  }

  return result;
}

TransientConfig* TransientConfig::m_instance = nullptr;

TransientConfig::TransientConfig() {
  m_instance = this;
}

TransientConfig::~TransientConfig() {
  if (m_instance == this) {
    m_instance = nullptr;
  }
}

bool TransientConfig::load(const std::filesystem::path& path) {
  nlohmann::ordered_json data;
  if (!m_file.read(path, data)) {
    imguiState.clear();
    m_settings = nlohmann::ordered_json::object();
    m_valid = false;
    return false;
  }

  return loadFromJson(data);
}

bool TransientConfig::loadFromJson(const nlohmann::ordered_json& parser) {
  m_valid = false;
  imguiState.clear();
  m_settings = nlohmann::ordered_json::object();
  if (!parser.is_object()) {
    return false;
  }

  if (auto it = parser.find("imguiState"); it != parser.end()) {
    if (!it->is_string()) {
      return false;
    }

    it->get_to(imguiState);
  }

  m_settings = parser;
  m_valid = true;
  return true;
}

bool TransientConfig::serialize(const std::filesystem::path& path) {
  if (!m_valid || (!m_file.existed() && !rpgm::projectExtensionsEnabled(path.parent_path().parent_path()))) {
    return false;
  }

  return m_file.write(path, serializeToJson());
}

nlohmann::ordered_json TransientConfig::serializeToJson() const {
  auto result = m_settings;
  if (result.contains("imguiState") || !imguiState.empty()) {
    result["imguiState"] = imguiState;
  }

  return result;
}
