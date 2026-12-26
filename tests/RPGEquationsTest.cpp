#include "Editor/Database/RPGEquations.hpp"
#include "Editor/Scripting/Preview/JavaMath.hpp"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void require(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "RPG equation test failed at %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  namespace equations = rpg::equations;
  for (const bool legacy : {false, true}) {
    Math::use2kRandom(legacy);
    Math::seed(617);
    require(Math::randomInt(0) == 0);
    const auto sample = Math::randomInt(31);
    Math::seed(617);
    require(sample < 31 && Math::randomInt(31) == sample);
  }

  std::array<int, 99> values{};
  for (int growth : {INT_MIN, 0, 10, 20, INT_MAX}) {
    equations::generateParameters(1, 9999, growth, values);
    require(values.front() == 1 && values.back() == 9999 && std::ranges::is_sorted(values));
    equations::generateParameters(INT_MAX, INT_MIN, growth, values);
    require(values.front() == INT_MAX && values.back() == INT_MIN && std::ranges::is_sorted(values, std::greater<>()));
  }
  equations::generateParameters(3, 101, 10, values);
  for (int i = 0; i < 99; ++i) {
    require(values[i] == i + 3);
  }
  for (int rank : {INT_MIN, 0, 1, 2, 3, 4, INT_MAX}) {
    for (int limit : {1, 999, 9999, INT_MAX}) {
      std::srand(617);
      equations::quickGenerateParameters(rank, limit, values);
      require(values.front() > 0 && values.back() <= limit && std::ranges::is_sorted(values));
      auto copy = values;
      std::srand(617);
      equations::quickGenerateParameters(rank, 0, limit, values);
      require(values == copy);
      equations::quickGenerateParameters(rank, 4, limit, values);
      require(values.front() > 0 && values.back() <= limit && std::ranges::is_sorted(values));
    }
  }
  equations::quickGenerateParameters(1, 0, values);
  require(values == std::array<int, 99>{});
  require(equations::experienceForLevel(1, 30, 20, 30, 30) == 0);
  require(equations::experienceForLevel(2, 30, 20, 30, 30) == 50);
  require(equations::experienceForLevel(INT_MAX, INT_MAX, INT_MAX, INT_MAX, INT_MAX) == UINT32_MAX);
}
