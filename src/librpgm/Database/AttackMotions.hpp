#pragma once

#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/System.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace rpgm {
// Weapon types and attack motions share slot numbers, including bare hands at zero.
// A project can add weapon types without saving corresponding motion rows.
class AttackMotions {
  using Json = nlohmann::ordered_json;

public:
  enum class Field : std::uint8_t {
    Type,
    Image,
  };

  explicit AttackMotions(const Json& system)
  : m_rows(array(system, "attackMotions"))
  , m_types(array(system, "weaponTypes")) {}

  AttackMotions(Json&&) = delete;

  [[nodiscard]] std::size_t size() const {
    if (m_rows == nullptr) {
      return 0;
    }

    return m_types == nullptr ? m_rows->size() : std::max(m_rows->size(), m_types->size());
  }

  [[nodiscard]] std::string_view weapon(std::size_t index) const {
    if (index == 0 || m_types == nullptr || index >= m_types->size() || !m_types->at(index).is_string()) {
      return {};
    }

    return m_types->at(index).get_ref<const std::string&>();
  }

  [[nodiscard]] std::optional<int> value(std::size_t index, Field field) const {
    if (index >= size()) {
      return std::nullopt;
    }

    if (index < m_rows->size()) {
      const auto& row = m_rows->at(index);
      if (!row.is_object()) {
        return std::nullopt;
      }

      const auto entry = row.find(key(field));
      if (entry != row.end()) {
        if (!fitsInt(*entry) || entry->get<int>() < 0) {
          return std::nullopt;
        }

        return entry->get<int>();
      }
    }

    const System::Motion defaults;
    return field == Field::Type ? magic_enum::enum_integer(defaults.type()) : magic_enum::enum_integer(defaults.weaponImageId());
  }

  struct Change {
    std::string path;
    Json value;
  };

  [[nodiscard]] std::optional<Change> change(std::size_t index, Field field, int id) const {
    const auto previous = value(index, field);
    if (!previous || *previous == id) {
      return std::nullopt;
    }

    const bool known = field == Field::Type ? magic_enum::enum_contains<MotionType>(id) : magic_enum::enum_contains<MotionImage>(id);
    if (!known) {
      return std::nullopt;
    }

    const auto* member = key(field);
    const Json::json_pointer path("/attackMotions");
    if (index < m_rows->size() && m_rows->at(index).contains(member)) {
      return Change{.path = (path / index / member).to_string(), .value = id};
    }

    auto rows = *m_rows;
    const Json defaults = System::Motion{};
    while (rows.size() <= index) {
      rows.push_back(defaults);
    }

    rows.at(index).update({{member, id}});
    return Change{.path = path.to_string(), .value = std::move(rows)};
  }

private:
  static const Json* array(const Json& system, const char* name) {
    const auto entry = system.find(name);
    return entry != system.end() && entry->is_array() ? &*entry : nullptr;
  }

  static const char* key(Field field) {
    return field == Field::Type ? "type" : "weaponImageId";
  }

  const Json* m_rows;
  const Json* m_types;
};
} // namespace rpgm
