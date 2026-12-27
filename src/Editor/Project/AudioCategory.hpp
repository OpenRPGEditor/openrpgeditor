#ifndef ORE_AUDIO_CATEGORY_HPP
#define ORE_AUDIO_CATEGORY_HPP

#include <cstdint>

namespace editor {
enum class AudioCategory : std::uint8_t {
  Bgm,
  Bgs,
  Me,
  Se,
};
} // namespace editor
#endif
