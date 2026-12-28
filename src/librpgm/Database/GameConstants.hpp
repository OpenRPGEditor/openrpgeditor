#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

struct GameConstants {
  friend void to_json(nlohmann::ordered_json& json, const GameConstants& constants);
  friend void from_json(const nlohmann::ordered_json& json, GameConstants& constants);

  enum class EditResult : std::uint8_t {
    Applied,
    Stale,
    Invalid,
    Duplicate,
    Failed,
  };

  // Omit the original alias to insert, or the replacement to remove.
  [[nodiscard]] static EditResult editAlias(nlohmann::ordered_json& group, int id, std::optional<std::string_view> original, std::optional<std::string_view> replacement);
  [[nodiscard]] static bool validExports(const nlohmann::ordered_json& document);

  enum class Type {
    Variable,
    Switch,
    Actor,
    Class,
    Skill,
    Item,
    Weapon,
    Armor,
    Enemy,
    Troop,
    State,
    Animation,
    Tileset,
    CommonEvent,
    Map
  };

  std::map<int, std::string> variables;
  std::map<int, std::string> switches;
  std::map<int, std::string> actors;
  std::map<int, std::string> classes;
  std::map<int, std::string> skills;
  std::map<int, std::string> items;
  std::map<int, std::string> weapons;
  std::map<int, std::string> armors;
  std::map<int, std::string> enemies;
  std::map<int, std::string> troops;
  std::map<int, std::string> states;
  std::map<int, std::string> animations;
  std::map<int, std::string> tilesets;
  std::map<int, std::string> commonEvents;
  std::map<int, std::string> maps;
  bool generateJS{false};

  static GameConstants load(const std::filesystem::path& path);
  bool serialize(const std::filesystem::path& path);

  bool generateConstantsJS(const std::filesystem::path& path);

  bool isValidName(Type type, int id, const std::string& constant);

  void swap(int keyOne, int keyTwo, std::map<int, std::string>& keyList) {
    std::string keyOneString = keyList.at(keyOne);
    std::string keyTwoString = keyList.at(keyTwo);
    keyList.at(keyOne) = keyTwoString;
    keyList.at(keyTwo) = keyOneString;
  }

  void requestMaps();
};

void to_json(nlohmann::ordered_json& json, const GameConstants& constants);
void from_json(const nlohmann::ordered_json& json, GameConstants& constants);