#pragma once

#include <cstdint>
#include <magic_enum/magic_enum.hpp>

namespace editor {
// The database tabs, saved selections and plugin tabs share this index space.
enum class DatabaseCategory : std::int8_t {
  Actor = 0,
  Class = 1,
  Skill = 2,
  Item = 3,
  Weapon = 4,
  Armor = 5,
  Enemy = 6,
  Troop = 7,
  State = 8,
  Animation = 9,
  Tileset = 10,
  CommonEvent = 11,
  System = 12,
  Types = 13,
  Terms = 14,
  GameConstants = 15,
  Templates = 16,
  Mappings = 17,
  Documentation = 18,
  Locales = 19,
};

[[nodiscard]] constexpr int categoryId(DatabaseCategory category) {
  return magic_enum::enum_integer(category);
}
} // namespace editor
