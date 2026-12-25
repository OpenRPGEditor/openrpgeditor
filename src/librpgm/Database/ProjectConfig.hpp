#pragma once

#include "Database/Globals.hpp"
#include "Database/ISettingsManager.hpp"
#include <map>

struct ProjectConfig {
  ProjectConfig();
  ~ProjectConfig();
  void clear();
  bool load(const std::filesystem::path& path);
  bool loadFromJson(const nlohmann::ordered_json& parser);

  [[nodiscard]] bool isValid() const {
    return m_valid;
  }

  static bool readStates(const nlohmann::ordered_json& parser, std::map<int, MapStateType>& result);
  bool serialize(const std::filesystem::path& path);
  [[nodiscard]] nlohmann::ordered_json serializeToJson() const;
  std::map<int, MapStateType> mapStateList;

  [[nodiscard]] static ProjectConfig* instance() {
    return m_instance;
  }

private:
  static ProjectConfig* m_instance;
  rpgm::SettingsFile m_file;
  nlohmann::ordered_json m_settings = nlohmann::ordered_json::object();
  bool m_valid{true};
};

struct TransientConfig {
  TransientConfig();
  ~TransientConfig();
  bool load(const std::filesystem::path& path);
  bool loadFromJson(const nlohmann::ordered_json& parser);
  bool serialize(const std::filesystem::path& path);
  [[nodiscard]] nlohmann::ordered_json serializeToJson() const;
  std::string imguiState;

  [[nodiscard]] static TransientConfig* instance() {
    return m_instance;
  }

private:
  static TransientConfig* m_instance;
  rpgm::SettingsFile m_file;
  nlohmann::ordered_json m_settings = nlohmann::ordered_json::object();
  bool m_valid{true};
};
