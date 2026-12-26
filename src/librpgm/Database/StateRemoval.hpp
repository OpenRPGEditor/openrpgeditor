#ifndef RPGM_DATABASE_STATE_REMOVAL_HPP
#define RPGM_DATABASE_STATE_REMOVAL_HPP

#include "Database/Globals.hpp"
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string_view>

namespace rpgm {
class StateRemoval {
public:
  using Json = nlohmann::ordered_json;

  explicit StateRemoval(const Json& state)
  : m_state(&state) {}

  StateRemoval(Json&&) = delete;

  [[nodiscard]] bool timed() const {
    return static_cast<AutoRemovalTiming>(number("autoRemovalTiming", 0)) != AutoRemovalTiming::None;
  }

  [[nodiscard]] bool byDamage() const {
    return flag("removeByDamage");
  }

  [[nodiscard]] bool byWalking() const {
    return flag("removeByWalking");
  }

  [[nodiscard]] int minimum() const {
    return number("minTurns", 1);
  }

  [[nodiscard]] int maximum() const {
    return number("maxTurns", 1);
  }

  // Only move the opposite endpoint when the edited bound passes it.
  [[nodiscard]] Json withMinimum(int turns) const {
    auto result = *m_state;
    result.update(Json{{"minTurns", turns}});
    if (turns > maximum()) {
      result.update(Json{{"maxTurns", turns}});
    }

    return result;
  }

  [[nodiscard]] Json withMaximum(int turns) const {
    auto result = *m_state;
    result.update(Json{{"maxTurns", turns}});
    if (turns < minimum()) {
      result.update(Json{{"minTurns", turns}});
    }

    return result;
  }

private:
  [[nodiscard]] int number(std::string_view key, int fallback) const {
    const auto field = m_state->find(key);
    return field != m_state->end() && field->is_number_integer() && *field >= std::numeric_limits<int>::min() && *field <= std::numeric_limits<int>::max() ? field->get<int>() : fallback;
  }

  [[nodiscard]] bool flag(std::string_view key) const {
    const auto field = m_state->find(key);
    return field != m_state->end() && *field == true;
  }

  const Json* m_state;
};
} // namespace rpgm

#endif
