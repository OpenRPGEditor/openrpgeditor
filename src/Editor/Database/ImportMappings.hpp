#pragma once
#include "Database/LcfMapping.hpp"
#include "Editor/App/TranslationKey.hpp"
#include <array>

namespace editor::imports {
struct Group {
  rpgm::LcfMapping::Group mapping;
  const char* title;
};

inline constexpr std::array GROUPS{
    Group{.mapping = rpgm::LcfMapping::VARIABLES, .title = trNoop("Variables")},
    Group{.mapping = rpgm::LcfMapping::SWITCHES, .title = trNoop("Switches")},
    Group{.mapping = rpgm::LcfMapping::COMMON_EVENTS, .title = trNoop("Common Events")},
    Group{.mapping = rpgm::LcfMapping::ACTORS, .title = trNoop("Actors")},
    Group{.mapping = rpgm::LcfMapping::STATES, .title = trNoop("States")},
    Group{.mapping = rpgm::LcfMapping::IMAGES, .title = trNoop("Images")},
    Group{.mapping = rpgm::LcfMapping::SOUNDS, .title = trNoop("Sounds")},
    Group{.mapping = rpgm::LcfMapping::CHARACTERS, .title = trNoop("Characters")},
};
} // namespace editor::imports
