#pragma once

#include "Database/DatabaseFiles.hpp"
#include "Database/Globals.hpp"
#include <array>
#include <nlohmann/json_fwd.hpp>
#include <string_view>

namespace rpgm::references {
struct Catalogue {
  SpecialDataParent parent{};
  SearchType type{};
  std::string_view file;

  [[nodiscard]] bool effects() const {
    return parent == SpecialDataParent::Skills || parent == SpecialDataParent::Items;
  }

  [[nodiscard]] std::string_view field() const {
    return effects() ? "effects" : "traits";
  }
};

inline constexpr std::array CATALOGUES{
    Catalogue{.parent = SpecialDataParent::Skills, .type = SearchType::Skill, .file = rpgm::files::SKILLS},
    Catalogue{.parent = SpecialDataParent::Items, .type = SearchType::Items, .file = rpgm::files::ITEMS},
    Catalogue{.parent = SpecialDataParent::Actors, .type = SearchType::Actor, .file = rpgm::files::ACTORS},
    Catalogue{.parent = SpecialDataParent::Classes, .type = SearchType::Class, .file = rpgm::files::CLASSES},
    Catalogue{.parent = SpecialDataParent::Weapon, .type = SearchType::Weapons, .file = rpgm::files::WEAPONS},
    Catalogue{.parent = SpecialDataParent::Armor, .type = SearchType::Armors, .file = rpgm::files::ARMORS},
    Catalogue{.parent = SpecialDataParent::Enemies, .type = SearchType::Enemy, .file = rpgm::files::ENEMIES},
    Catalogue{.parent = SpecialDataParent::States, .type = SearchType::State, .file = rpgm::files::STATES},
};

[[nodiscard]] constexpr const Catalogue* findCatalogue(auto value, auto member) {
  for (const auto& entry : CATALOGUES) {
    if (entry.*member == value) {
      return &entry;
    }
  }

  return nullptr;
}

// Validate a staged database row without projecting or copying its command list.
[[nodiscard]] bool hasEntry(const nlohmann::ordered_json& rows, std::string_view file, int id, int entry, int learningSkill = 0);
} // namespace rpgm::references
