#pragma once
#include "Editor/App/Translation.hpp"
#include <array>
#include <string_view>

namespace editor::constants {
struct Group {
  const char* key;
  const char* title;
  const char* file;
  const char* prefix;
  const char* singular;
  const char* fallback;
};

inline constexpr std::array groups{
    Group{"variables", trNoop("Variables"), "System.json", "VAR_", "Variable", "VARIABLE"},
    Group{"switches", trNoop("Switches"), "System.json", "SW_", "Switch", "SWITCH"},
    Group{"actors", trNoop("Actors"), "Actors.json", "ACT_", "Actor", "ACTOR"},
    Group{"classes", trNoop("Classes"), "Classes.json", "CLS_", "Class", "CLASS"},
    Group{"skills", trNoop("Skills"), "Skills.json", "SKL_", "Skill", "SKILL"},
    Group{"items", trNoop("Items"), "Items.json", "ITM_", "Item", "ITEM"},
    Group{"weapons", trNoop("Weapons"), "Weapons.json", "WPN_", "Weapon", "WEAPON"},
    Group{"armors", trNoop("Armors"), "Armors.json", "ARM_", "Armor", "ARMOR"},
    Group{"enemies", trNoop("Enemies"), "Enemies.json", "ENM_", "Enemy", "ENEMY"},
    Group{"troops", trNoop("Troops"), "Troops.json", "TRP_", "Troop", "TROOP"},
    Group{"states", trNoop("States"), "States.json", "STA_", "State", "STATE"},
    Group{"animations", trNoop("Animations"), "Animations.json", "ANM_", "Animation", "ANIMATION"},
    Group{"tilesets", trNoop("Tilesets"), "Tilesets.json", "TLS_", "Tileset", "TILESET"},
    Group{"commonEvents", trNoop("Common Events"), "CommonEvents.json", "CMN_", "Common Event", "COMMON_EVENT"},
    Group{"maps", trNoop("Maps"), "MapInfos.json", "MAP_", "Map", "MAP"},
};

inline bool validAlias(std::string_view alias) {
  return !alias.empty() && alias.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_$") == alias.npos;
}
} // namespace editor::constants
