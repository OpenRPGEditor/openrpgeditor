#include "Editor/Scripting/Preview/JavaMath.hpp"

#include <cmath>
#include <ctime>
#include <random>

namespace Math {
static auto generator = std::mt19937(std::time(nullptr) & 0x7FFFFFFF);
static bool use2k = false;

void use2kRandom(bool use) {
  use2k = use;
}

double random() {
  return randomInt(0x7FFFFFFF) / static_cast<double>(0x7FFFFFFF);
}

uint32_t randomInt(const uint32_t max) {
  if (max == 0) {
    return 0;
  }

  if (!use2k) {
    return std::uniform_int_distribution<uint32_t>(0, max - 1)(generator);
  }

  if (max == 0xFFFFFFFF) {
    return generator() & 0x7FFFFFFF;
  }

  const uint32_t threshold = -max % max;
  while (true) {
    const uint32_t sample = static_cast<uint32_t>(generator());
    if (sample >= threshold) {
      return sample % max;
    }
  }
}

double mod(const double x, const int y) {
  return fmod(fmod(x, y) + y, y);
}

void seed(const int seed) {
  generator = std::mt19937(seed);
}

} // namespace Math