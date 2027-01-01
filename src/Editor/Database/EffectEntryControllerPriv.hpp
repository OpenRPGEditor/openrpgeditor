#ifndef ORE_EFFECT_ENTRY_CONTROLLER_PRIV_HPP
#define ORE_EFFECT_ENTRY_CONTROLLER_PRIV_HPP

#include "Database/EffectEntry.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace editor::effect {
enum class Unit : std::uint8_t {
  None,
  Percent,
  Points,
  Turns,
};

struct Type {
  int category;
  int code;
  const char* title;
  std::string_view source;
  Unit unit = Unit::None;
  int min = 0;
  int max = 100;
  int initial = 0;
  int fixed = 0;
};

inline std::string display(double value) {
  return std::format("{:.10g}", value);
}

class EntryController {
public:
  enum class Error : std::uint8_t {
    None,
    Amount,
    Fixed,
  };

  void begin(const Type& type, const rpgm::EffectEntry& entry, std::optional<int> target) {
    m_original = target;
    const double scale = type.unit == Unit::Percent ? 100. : 1.;
    m_amount = display(target ? entry.amount() * scale : type.initial);
    m_fixed = display(target ? entry.fixed() : 0.);
  }

  [[nodiscard]] const std::string& amount() const {
    return m_amount;
  }

  [[nodiscard]] const std::string& fixed() const {
    return m_fixed;
  }

  [[nodiscard]] static std::string step(const Type& type, bool fixed, std::string_view text, int delta) {
    const double low = fixed ? -type.fixed : type.min;
    const double high = fixed ? type.fixed : type.max;
    return display(std::clamp(parse(text).value_or(0.) + delta, low, high));
  }

  [[nodiscard]] Error validate(const Type& type, std::optional<int> target, std::string_view amount, std::string_view fixed, rpgm::EffectEntry::Changes& changes) const {
    const bool replace = !m_original.has_value();
    rpgm::EffectEntry::Changes next;
    if (replace || (target && target != m_original)) {
      next.target = target.value_or(0);
    }

    if (type.unit != Unit::None && (replace || amount != m_amount)) {
      const auto value = parse(amount);
      if (!value || *value < type.min || *value > type.max || (type.unit != Unit::Percent && *value != std::trunc(*value))) {
        return Error::Amount;
      }

      if (type.unit == Unit::Percent) {
        next.rate = *value / 100.;
      } else {
        next.points = static_cast<int>(*value);
      }
    } else if (replace) {
      next.points = 0;
    }

    if (type.fixed != 0 && (replace || fixed != m_fixed)) {
      const auto value = parse(fixed);
      if (!value || std::abs(*value) > type.fixed || std::trunc(*value) != *value) {
        return Error::Fixed;
      }

      next.fixed = static_cast<int>(*value);
    } else if (replace) {
      next.fixed = 0;
    }

    changes = next;
    return Error::None;
  }

  [[nodiscard]] static std::optional<double> parse(std::string_view text) {
    if (text.empty()) {
      return std::nullopt;
    }

    double value{};
    const auto* end = std::to_address(text.end());
    const auto parsed = std::from_chars(std::to_address(text.begin()), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value)) {
      return std::nullopt;
    }

    return value;
  }

private:
  std::optional<int> m_original;
  std::string m_amount;
  std::string m_fixed;
};
} // namespace editor::effect

#endif
