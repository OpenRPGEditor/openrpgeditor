#ifndef RPGM_EFFECT_ENTRY_HPP
#define RPGM_EFFECT_ENTRY_HPP

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string_view>

namespace rpgm {
// Effects and traits share code and dataId, but use different value fields.
// Patch the source object so plugin keys and omitted fields survive editing.
class EffectEntry {
public:
  using Json = nlohmann::ordered_json;

  EffectEntry(const Json& entry, bool trait)
  : m_entry(&entry)
  , m_trait(trait) {}

  [[nodiscard]] double amount() const {
    return number(amountKey());
  }

  [[nodiscard]] double fixed() const {
    return number("value2");
  }

  struct Changes {
    std::optional<int> target;
    std::optional<double> rate;
    std::optional<int> points;
    std::optional<int> fixed;

    [[nodiscard]] bool empty() const {
      return !target && !rate && !points && !fixed;
    }
  };

  [[nodiscard]] Json updated(int code, const Changes& changes) const {
    auto result = m_entry->is_object() ? *m_entry : Json::object();
    result.update(Json{{"code", code}});
    if (changes.target) {
      result.update(Json{{"dataId", *changes.target}});
    }

    if (changes.rate) {
      result.update(Json{{amountKey(), *changes.rate}});
    } else if (changes.points) {
      result.update(Json{{amountKey(), *changes.points}});
    }

    if (!m_trait && changes.fixed) {
      result.update(Json{{"value2", *changes.fixed}});
    }

    return result;
  }

private:
  [[nodiscard]] const char* amountKey() const {
    return m_trait ? "value" : "value1";
  }

  [[nodiscard]] double number(std::string_view key) const {
    const auto value = m_entry->find(key);
    return value != m_entry->end() && value->is_number() ? value->get<double>() : 0.;
  }

  const Json* m_entry;
  bool m_trait;
};
} // namespace rpgm

#endif
