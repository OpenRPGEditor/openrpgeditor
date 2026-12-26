#ifndef ORE_ANIMATION_PLAYBACK_HPP
#define ORE_ANIMATION_PLAYBACK_HPP

#include "Editor/Graphics/CellAnimation.hpp"

#include <bitset>
#include <cstddef>
#include <set>

namespace editor {
// Transient preview filters. A single MV timing can contribute a sound and
// a flash to different tracks, so neither component can mask the other.
struct AnimationPlayback {
  std::bitset<CellAnimation::LAYER_COUNT> hiddenCells;
  std::set<std::size_t> mutedSounds;
  std::set<std::size_t> hiddenFlashes;
  bool hideEffect{};
  bool operator==(const AnimationPlayback&) const = default;
};
} // namespace editor

#endif
