#ifndef RPGM_DATABASE_PICTURE_EASING_HPP
#define RPGM_DATABASE_PICTURE_EASING_HPP

#include <cstdint>

enum class PictureEasing : std::uint8_t {
  Linear,
  SlowStart,
  SlowEnd,
  SlowStartAndEnd,
};

#endif
