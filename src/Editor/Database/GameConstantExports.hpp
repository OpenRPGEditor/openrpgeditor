#pragma once
#include "Database/DatabaseFiles.hpp"
#include "Editor/App/TranslationKey.hpp"
#include <array>
#include <string_view>

namespace editor::constants {
struct Group {
  const char* key;
  const char* title;
  std::string_view file;
  const char* prefix;
  const char* singular;
  const char* fallback;
};

inline constexpr std::array gkGroups{
    Group{.key = "variables", .title = trNoop("Variables"), .file = rpgm::files::SYSTEM, .prefix = "VAR_", .singular = "Variable", .fallback = "VARIABLE"},
    Group{.key = "switches", .title = trNoop("Switches"), .file = rpgm::files::SYSTEM, .prefix = "SW_", .singular = "Switch", .fallback = "SWITCH"},
    Group{.key = "actors", .title = trNoop("Actors"), .file = rpgm::files::ACTORS, .prefix = "ACT_", .singular = "Actor", .fallback = "ACTOR"},
    Group{.key = "classes", .title = trNoop("Classes"), .file = rpgm::files::CLASSES, .prefix = "CLS_", .singular = "Class", .fallback = "CLASS"},
    Group{.key = "skills", .title = trNoop("Skills"), .file = rpgm::files::SKILLS, .prefix = "SKL_", .singular = "Skill", .fallback = "SKILL"},
    Group{.key = "items", .title = trNoop("Items"), .file = rpgm::files::ITEMS, .prefix = "ITM_", .singular = "Item", .fallback = "ITEM"},
    Group{.key = "weapons", .title = trNoop("Weapons"), .file = rpgm::files::WEAPONS, .prefix = "WPN_", .singular = "Weapon", .fallback = "WEAPON"},
    Group{.key = "armors", .title = trNoop("Armors"), .file = rpgm::files::ARMORS, .prefix = "ARM_", .singular = "Armor", .fallback = "ARMOR"},
    Group{.key = "enemies", .title = trNoop("Enemies"), .file = rpgm::files::ENEMIES, .prefix = "ENM_", .singular = "Enemy", .fallback = "ENEMY"},
    Group{.key = "troops", .title = trNoop("Troops"), .file = rpgm::files::TROOPS, .prefix = "TRP_", .singular = "Troop", .fallback = "TROOP"},
    Group{.key = "states", .title = trNoop("States"), .file = rpgm::files::STATES, .prefix = "STA_", .singular = "State", .fallback = "STATE"},
    Group{.key = "animations", .title = trNoop("Animations"), .file = rpgm::files::ANIMATIONS, .prefix = "ANM_", .singular = "Animation", .fallback = "ANIMATION"},
    Group{.key = "tilesets", .title = trNoop("Tilesets"), .file = rpgm::files::TILESETS, .prefix = "TLS_", .singular = "Tileset", .fallback = "TILESET"},
    Group{.key = "commonEvents", .title = trNoop("Common Events"), .file = rpgm::files::COMMON_EVENTS, .prefix = "CMN_", .singular = "Common Event", .fallback = "COMMON_EVENT"},
    Group{.key = "maps", .title = trNoop("Maps"), .file = rpgm::files::MAP_INFOS, .prefix = "MAP_", .singular = "Map", .fallback = "MAP"},
};

[[nodiscard]] constexpr const Group* findGroup(std::string_view key) {
  for (const auto& group : gkGroups) {
    if (key == group.key) {
      return &group;
    }
  }

  return nullptr;
}
} // namespace editor::constants
