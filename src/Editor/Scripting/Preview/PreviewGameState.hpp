#ifndef ORE_PREVIEW_GAME_STATE_HPP
#define ORE_PREVIEW_GAME_STATE_HPP

#include <array>
#include <nlohmann/json.hpp>

namespace editor {
// The play-test panel owns these values. Detaching drops the last owner.
struct PreviewGameState {
  nlohmann::json summary;
  std::array<nlohmann::json, 2> values;
};
} // namespace editor

#endif
