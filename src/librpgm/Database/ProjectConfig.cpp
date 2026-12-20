#include "Database/ProjectConfig.hpp"

#include <fstream>

ProjectConfig* ProjectConfig::m_instance = nullptr;

ProjectConfig::ProjectConfig() { m_instance = this; }
bool ProjectConfig::load(const std::filesystem::path& path) {
  std::ifstream file(path);
  return file && loadFromJson(nlohmann::ordered_json::parse(file, nullptr, false));
}
bool ProjectConfig::loadFromJson(const nlohmann::ordered_json& parser) {
  if (!parser.is_object())
    return false;
  const auto it = parser.find("mapStateList");
  if (it == parser.end())
    return true;
  if (!it->is_array())
    return false;
  for (const auto& pair : *it)
    if (!pair.is_array() || pair.size() != 2 || !pair[0].is_number_integer() || !pair[1].is_number_integer())
      return false;
  it->get_to(mapStateList);
  return true;
}
void ProjectConfig::serialize(const std::filesystem::path& path) {
  std::error_code error;
  if (!path.parent_path().empty())
    std::filesystem::create_directories(path.parent_path(), error);
  if (error)
    return;

  if (std::ofstream f(path); f.is_open()) {
    f << serializeToJson().dump(4);
  }
}

nlohmann::ordered_json ProjectConfig::serializeToJson() {
  return {
      {"mapStateList", mapStateList}, //
  };
}

TransientConfig* TransientConfig::m_instance = nullptr;

TransientConfig::TransientConfig() { m_instance = this; }

bool TransientConfig::load(const std::filesystem::path& path) {
  std::ifstream file(path);
  return file && loadFromJson(nlohmann::ordered_json::parse(file, nullptr, false));
}
bool TransientConfig::loadFromJson(const nlohmann::ordered_json& parser) {
  if (!parser.is_object())
    return false;
  const auto it = parser.find("imguiState");
  if (it == parser.end())
    return true;
  if (!it->is_string())
    return false;
  it->get_to(imguiState);
  return true;
}
void TransientConfig::serialize(const std::filesystem::path& path) {
  std::error_code error;
  if (!path.parent_path().empty())
    std::filesystem::create_directories(path.parent_path(), error);
  if (error)
    return;

  if (std::ofstream f(path); f.is_open()) {
    f << serializeToJson().dump(4);
  }
}

nlohmann::ordered_json TransientConfig::serializeToJson() {
  return {
      {"imguiState", imguiState},
  };
}