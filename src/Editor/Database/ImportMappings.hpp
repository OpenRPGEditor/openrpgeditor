#pragma once
#include "Editor/App/Translation.hpp"
#include <array>

namespace editor::imports {
struct Group {
  const char* key;
  const char* title;
  const char* catalogue;
};

inline constexpr std::array GROUPS{
    Group{"variable_mapping", trNoop("Variables"), "variables"}, Group{"switch_mapping", trNoop("Switches"), "switches"},      Group{"common_mapping", trNoop("Common Events"), "commonEvents"},
    Group{"actor_mapping", trNoop("Actors"), "actors"},          Group{"state_mapping", trNoop("States"), "states"},           Group{"image_mapping", trNoop("Images"), nullptr},
    Group{"sound_mapping", trNoop("Sounds"), nullptr},           Group{"characterName_mapping", trNoop("Characters"), nullptr}};
} // namespace editor::imports
