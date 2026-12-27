#ifndef ORE_EFFECT_LIFETIME_HPP
#define ORE_EFFECT_LIFETIME_HPP

#include <cstdint>

namespace editor {
// Authored ticks are the raw Effekseer term, before preview speed. A fixed
// authored term does not imply that the runtime stops on that tick.
struct EffectLifetime {
  enum class Kind : std::uint8_t {
    Unknown,
    Fixed,
    Range,
    Unbounded,
    Measured,
  };

  Kind kind{Kind::Unknown};
  int minTicks{};
  int maxTicks{};
  // First inactive 60 Hz preview frame. Zero until completion is observed.
  int frames{};

  bool operator==(const EffectLifetime&) const = default;
};
} // namespace editor

#endif
