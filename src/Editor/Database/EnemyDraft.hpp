#ifndef ORE_ENEMY_DRAFT_HPP
#define ORE_ENEMY_DRAFT_HPP

#include "Database/EnemyEntries.hpp"
#include "Database/Globals.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordBindingPriv.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace editor::record {
inline constexpr std::array DROP_KINDS{"", "items", "weapons", "armors"};

class EnemyDraft {
public:
  enum class Result : std::uint8_t {
    Saved,
    Conflict,
    Invalid,
  };

  struct Parameters {
    int rating{};
    int level{};
    int first{};
    int second{};
  };

  explicit EnemyDraft(Selection& selection)
  : m_selected(&selection) {}

  [[nodiscard]] bool openDrop(int index) {
    const auto item = rpgm::EnemyEntries(m_selected->value()).drop(index);
    if (!item || !validKind(item->kind)) {
      return false;
    }

    capture("dropItems", index);
    m_drop = *item;
    m_ids.fill(1);
    return true;
  }

  [[nodiscard]] static bool validKind(int kind) {
    return kind >= 0 && static_cast<std::size_t>(kind) < DROP_KINDS.size();
  }

  [[nodiscard]] bool changeKind(int kind) {
    if (!validKind(kind) || kind == m_drop.kind) {
      return false;
    }

    m_ids.at(m_drop.kind) = m_drop.id;
    m_drop.kind = kind;
    m_drop.id = m_ids.at(kind);
    return true;
  }

  [[nodiscard]] const rpgm::EnemyEntries::Drop& drop() const {
    return m_drop;
  }

  void setDropId(int id) {
    m_drop.id = id;
  }

  [[nodiscard]] Result applyDrop(int denominator) const {
    if (!current("dropItems")) {
      return Result::Conflict;
    }

    auto value = m_drop;
    value.denominator = denominator;
    const rpgm::EnemyEntries entries(m_selected->value());
    if (entries.drop(m_index) == value) {
      return Result::Saved;
    }

    auto rows = entries.withDrop(m_index, value);
    return rows && m_selected->set("dropItems", std::move(*rows)) ? Result::Saved : Result::Invalid;
  }

  [[nodiscard]] bool openAction(int index, int selectedRow) {
    const auto item = rpgm::EnemyEntries(m_selected->value()).action(index);
    if (!item) {
      return false;
    }

    capture("actions", index);
    m_previousRow = index < 0 ? selectedRow : index;
    m_action = *item;
    m_state = item->condition == ActionCondition::State ? item->first : 1;
    m_switch = item->condition == ActionCondition::Switch ? item->first : 1;
    return true;
  }

  [[nodiscard]] int index() const {
    return m_index;
  }

  [[nodiscard]] const rpgm::EnemyEntries::Action& action() const {
    return m_action;
  }

  void setCondition(ActionCondition condition) {
    m_action.condition = condition;
  }

  void setSkill(int id) {
    m_action.skill = id;
  }

  void setState(int id) {
    m_state = id;
  }

  [[nodiscard]] int stateId() const {
    return m_state;
  }

  void setSwitch(int id) {
    m_switch = id;
  }

  [[nodiscard]] int switchId() const {
    return m_switch;
  }

  [[nodiscard]] Result applyAction(const Parameters& inputs) const {
    if (!current("actions")) {
      return Result::Conflict;
    }

    auto value = m_action;
    value.rating = inputs.rating;
    value.second = 0;
    switch (value.condition) {
    case ActionCondition::Turn:
    case ActionCondition::HP:
    case ActionCondition::MP:
      value.first = inputs.first;
      value.second = inputs.second;
      break;
    case ActionCondition::State:
      value.first = m_state;
      break;
    case ActionCondition::Party_Level:
      value.first = inputs.level;
      break;
    case ActionCondition::Switch:
      value.first = m_switch;
      break;
    default:
      value.first = 0;
      break;
    }

    auto rows = rpgm::EnemyEntries(m_selected->value()).withAction(m_index, value);
    if (!rows || rows->empty() || !std::in_range<int>(rows->size() - 1)) {
      return Result::Invalid;
    }

    const int position = m_index < 0 ? static_cast<int>(rows->size() - 1) : m_index;
    const DatabasePages::RowHistory selection{.before = m_previousRow, .after = position};
    return m_selected->set("actions", std::move(*rows), selection) ? Result::Saved : Result::Invalid;
  }

  [[nodiscard]] bool sameEnemy() const {
    return m_displayed.matches(*m_selected);
  }

  void bindActions() {
    m_displayed = RecordBinding(*m_selected);
    m_actions = field(m_selected->value(), "actions");
  }

  [[nodiscard]] Result removeAction(int index) const {
    if (index < 0 || !m_actions.is_array() || static_cast<std::size_t>(index) >= m_actions.size()) {
      return Result::Invalid;
    }

    // Never delete a replacement row, even if a reload reused the same path.
    // Other rows and fields may have changed since the table was populated.
    const auto slot = static_cast<std::size_t>(index);
    const auto& enemy = m_selected->value();
    if (!sameEnemy() || at(field(enemy, "actions"), slot) != m_actions.at(slot)) {
      return Result::Conflict;
    }

    auto rows = rpgm::EnemyEntries(enemy).withoutAction(index);
    if (!rows) {
      return Result::Invalid;
    }

    const DatabasePages::RowHistory selection{.before = index, .after = std::cmp_less(index, rows->size()) ? index : index - 1};
    return m_selected->set("actions", std::move(*rows), selection) ? Result::Saved : Result::Invalid;
  }

private:
  void capture(std::string_view key, int index) {
    const auto& enemy = m_selected->value();
    m_binding = RecordBinding(*m_selected);
    m_key = key;
    m_index = index;
    m_original = index < 0 ? Json{} : row(enemy);
  }

  // A new action appends at the current end. Existing slots must still contain the row we opened.
  [[nodiscard]] const Json& row(const Json& enemy) const {
    return at(field(enemy, m_key), static_cast<std::size_t>(m_index));
  }

  [[nodiscard]] bool current(std::string_view key) const {
    return key == m_key && m_binding.matches(*m_selected) && (m_index < 0 || row(m_selected->value()) == m_original);
  }

  Selection* m_selected;
  RecordBinding m_displayed;
  Json m_actions;
  RecordBinding m_binding;
  std::string m_key;
  int m_index{-1};
  int m_previousRow{-1};
  Json m_original;
  rpgm::EnemyEntries::Drop m_drop;
  std::array<int, DROP_KINDS.size()> m_ids{};
  rpgm::EnemyEntries::Action m_action;
  int m_state{1};
  int m_switch{1};
};
} // namespace editor::record

#endif
