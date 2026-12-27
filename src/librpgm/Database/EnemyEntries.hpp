#ifndef RPGM_DATABASE_ENEMY_ENTRIES_HPP
#define RPGM_DATABASE_ENEMY_ENTRIES_HPP

#include "Database/Enemy.hpp"
#include "Database/Globals.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string_view>

namespace rpgm {
class EnemyEntries {
public:
  using Json = nlohmann::ordered_json;

  struct Action {
    ActionCondition condition{ActionCondition::Always};
    int skill{1};
    int rating{5};
    int first{};
    int second{};
  };

  struct Drop {
    int kind{};
    int id{1};
    int denominator{1};

    bool operator==(const Drop&) const = default;
  };

  explicit EnemyEntries(const Json& enemy)
  : m_enemy(&enemy) {}

  EnemyEntries(Json&&) = delete;

  [[nodiscard]] std::size_t actionCount() const {
    const auto rows = m_enemy->find("actions");
    return rows != m_enemy->end() && rows->is_array() ? rows->size() : 0;
  }

  [[nodiscard]] std::optional<Action> action(int index) const {
    const auto rows = m_enemy->find("actions");
    if (index == -1 && (rows == m_enemy->end() || rows->is_array())) {
      return Action{};
    }

    if (index < 0 || static_cast<std::size_t>(index) >= actionCount()) {
      return std::nullopt;
    }

    const auto& row = rows->at(index);
    if (!row.is_object()) {
      return std::nullopt;
    }

    const auto condition = static_cast<ActionCondition>(integer(row, "conditionType", 0));
    const auto factor = percentage(condition) ? 100.0 : 1.0;
    return Action{
        .condition = condition,
        .skill = integer(row, "skillId", 1),
        .rating = integer(row, "rating", 5),
        .first = parameter(row, "conditionParam1", factor),
        .second = parameter(row, "conditionParam2", factor),
    };
  }

  [[nodiscard]] std::optional<Drop> drop(int index) const {
    const auto rows = m_enemy->find("dropItems");
    if (index < 0 || (rows != m_enemy->end() && !rows->is_array())) {
      return std::nullopt;
    }

    if (rows == m_enemy->end() || static_cast<std::size_t>(index) >= rows->size()) {
      return Drop{};
    }

    const auto& row = rows->at(index);
    if (!row.is_object()) {
      return std::nullopt;
    }

    return Drop{.kind = integer(row, "kind", 0), .id = integer(row, "dataId", 1), .denominator = integer(row, "denominator", 1)};
  }

  [[nodiscard]] std::optional<Json> withDrop(int index, const Drop& value) const {
    const auto original = drop(index);
    if (!original || index >= 3) {
      return std::nullopt;
    }

    auto rows = m_enemy->value("dropItems", Json::array());
    while (rows.size() <= static_cast<std::size_t>(index)) {
      rows.push_back({{"kind", 0}, {"dataId", 1}, {"denominator", 1}});
    }

    auto& row = rows.at(index);
    if (value.kind != original->kind) {
      set(row, "kind", value.kind);
    }

    // MV and MZ read both fields directly, even when the editor shows their defaults.
    const bool active = value.kind > 0;
    if (value.id != original->id || (active && !row.contains("dataId"))) {
      set(row, "dataId", value.id);
    }

    if (value.denominator != original->denominator || (active && !row.contains("denominator"))) {
      set(row, "denominator", value.denominator);
    }

    return rows;
  }

  [[nodiscard]] std::optional<Json> withoutAction(int index) const {
    if (index < 0 || static_cast<std::size_t>(index) >= actionCount()) {
      return std::nullopt;
    }

    auto rows = m_enemy->at("actions");
    rows.erase(static_cast<std::size_t>(index));
    return rows;
  }

  [[nodiscard]] std::optional<Json> withAction(int index, const Action& value) const {
    const auto original = action(index);
    if (!original) {
      return std::nullopt;
    }

    auto rows = m_enemy->value("actions", Json::array());
    if (index < 0) {
      rows.push_back(Enemy::Action{});
    }

    auto& row = index < 0 ? rows.back() : rows.at(index);
    if (value.skill != original->skill) {
      set(row, "skillId", value.skill);
    }

    if (value.rating != original->rating) {
      set(row, "rating", value.rating);
    }

    const auto type = value.condition;
    const bool changed = type != original->condition;
    if (changed) {
      set(row, "conditionType", type);
    }

    // Compare the displayed values before writing so a rating edit cannot
    // round a fractional threshold or clear a plugin's unused parameter.
    const bool range = type == ActionCondition::Turn || percentage(type);
    const bool single = type == ActionCondition::State || type == ActionCondition::Party_Level || type == ActionCondition::Switch;
    if (changed || ((range || single) && value.first != original->first)) {
      set(row, "conditionParam1", percentage(type) ? Json(value.first / 100.) : Json(value.first));
    }

    if (changed || (range && value.second != original->second)) {
      set(row, "conditionParam2", percentage(type) ? Json(value.second / 100.) : Json(value.second));
    }

    // Equal displayed percentages can still cross an untouched fractional
    // endpoint. Keep its precision unless this edit made the range empty.
    if (!changed && percentage(type) && value.first == value.second && (value.first != original->first || value.second != original->second)) {
      const auto low = row.find("conditionParam1");
      const auto high = row.find("conditionParam2");
      if (low != row.end() && high != row.end() && low->is_number() && high->is_number() && *low > *high) {
        if (value.first != original->first) {
          *high = *low;
        } else {
          *low = *high;
        }
      }
    }

    return rows;
  }

private:
  static void set(Json& row, const char* key, const Json& value) {
    row.update(Json{{key, value}});
  }

  static bool percentage(ActionCondition type) {
    return type == ActionCondition::HP || type == ActionCondition::MP;
  }

  static int integer(const Json& row, std::string_view key, int fallback) {
    const auto field = row.find(key);
    return field != row.end() && field->is_number_integer() && *field >= std::numeric_limits<int>::min() && *field <= std::numeric_limits<int>::max() ? field->get<int>() : fallback;
  }

  static int parameter(const Json& row, std::string_view key, double factor) {
    const auto field = row.find(key);
    if (field == row.end() || !field->is_number()) {
      return 0;
    }

    return static_cast<int>(std::clamp(std::round(field->get<double>() * factor), 0., static_cast<double>(std::numeric_limits<int>::max())));
  }

  const Json* m_enemy;
};
} // namespace rpgm

#endif
