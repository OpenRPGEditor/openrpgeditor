#include "Editor/Database/RPGEquations.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace rpg::equations {
uint32_t experienceForLevel(const int level, const int basis, const int extra, const int accelA, const int accelB) {
  if (level <= 1 || accelB <= 0) {
    return 0;
  }
  const double n = level;
  double result = basis == 0 ? 0. : basis * std::pow(n - 1, 0.9 + accelA / 250.);
  result *= n * (n + 1) / (6 + n * n / 50 / accelB);
  result += (n - 1) * extra;
  return static_cast<uint32_t>(std::clamp(std::round(result), 0., double(std::numeric_limits<uint32_t>::max())));
}

// Slots 0..98 store levels 1..99. Only the engine's JSON representation
// has a spare slot at the beginning.
void generateParameters(const int value1, const int value2, const int growth, std::array<int, 99>& parameters) {
  const double delta = double(value2) - value1;
  const int curve = std::clamp(growth, 0, 20) - 10;
  for (size_t i = 0; i < parameters.size(); ++i) {
    const double linear = value1 + delta * i / 98;
    const double quadratic = value1 + delta * i * i / 98 / 98;
    const double value = std::ceil((quadratic * curve + linear * (10 - curve)) / 10);
    parameters[i] = static_cast<int>(std::clamp(value, double(std::min(value1, value2)), double(std::max(value1, value2))));
  }
}

void quickGenerateParameters(const int rank, const int paramId, const int maxValue, std::array<int, 99>& parameters) {
  if (maxValue <= 0) {
    parameters.fill(0);
    return;
  }
  const auto scale = [&](int base, int spread) {
    const double jitter = std::rand() / (RAND_MAX + 1.);
    const double value = (base + (std::clamp(rank, 0, 4) + jitter) * spread) * maxValue / 10000.;
    return static_cast<int>(std::clamp(std::round(value) + (paramId >= 2 ? 5. : 0.), 1., double(maxValue)));
  };
  const int first = scale(200, 100);
  const int last = scale(4000, 1000);
  generateParameters(first, last, 10, parameters);
}

void quickGenerateParameters(const int rank, const int maxValue, std::array<int, 99>& parameters) {
  quickGenerateParameters(rank, 0, maxValue, parameters);
}
} // namespace rpg::equations
