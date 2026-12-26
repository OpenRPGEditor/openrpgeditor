#ifndef RPGM_DATABASE_FILES_HPP
#define RPGM_DATABASE_FILES_HPP

#include <array>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

namespace rpgm::files {
inline constexpr std::string_view ACTORS = "Actors.json";
inline constexpr std::string_view CLASSES = "Classes.json";
inline constexpr std::string_view SKILLS = "Skills.json";
inline constexpr std::string_view ITEMS = "Items.json";
inline constexpr std::string_view WEAPONS = "Weapons.json";
inline constexpr std::string_view ARMORS = "Armors.json";
inline constexpr std::string_view ENEMIES = "Enemies.json";
inline constexpr std::string_view TROOPS = "Troops.json";
inline constexpr std::string_view STATES = "States.json";
inline constexpr std::string_view ANIMATIONS = "Animations.json";
inline constexpr std::string_view TILESETS = "Tilesets.json";
inline constexpr std::string_view COMMON_EVENTS = "CommonEvents.json";
inline constexpr std::string_view SYSTEM = "System.json";
inline constexpr std::string_view MAP_INFOS = "MapInfos.json";

// MV and MZ load these in the same order, including in battle tests.
inline constexpr std::array CORE{ACTORS, CLASSES, SKILLS, ITEMS, WEAPONS, ARMORS, ENEMIES, TROOPS, STATES, ANIMATIONS, TILESETS, COMMON_EVENTS, SYSTEM, MAP_INFOS};

[[nodiscard]] inline std::string mapName(int id) {
  return std::format("Map{:03}.json", id);
}

// FileQueue takes paths relative to the project. DatabaseDocuments already
// owns the data directory and needs only the filename.
[[nodiscard]] inline std::string projectRelative(std::string_view name) {
  return std::format("data/{}", name);
}

[[nodiscard]] inline std::filesystem::path dataFile(const std::filesystem::path& directory, std::string_view name) {
  return directory / name;
}
} // namespace rpgm::files

#endif
