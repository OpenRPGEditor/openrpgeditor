#include "Editor/Database/TroopLayout.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace TroopLayout {

std::string autoName(const std::vector<int>& enemyIds, const std::function<std::string(int)>& nameOf) {
  // Each name and how many of it, in the order they first appear
  std::vector<std::pair<std::string, int>> counts;
  for (const int id : enemyIds) {
    std::string name = nameOf(id);
    if (name.empty()) {
      continue;
    }

    if (auto it = std::ranges::find(counts, name, &std::pair<std::string, int>::first); it != counts.end()) {
      ++it->second;
    } else {
      counts.emplace_back(std::move(name), 1);
    }
  }

  std::string result;
  for (const auto& [name, count] : counts) {
    if (!result.empty()) {
      result += ", ";
    }

    result += name;
    if (count > 1) {
      result += "*" + std::to_string(count);
    }
  }

  return result;
}

std::vector<int> alignedX(const std::vector<int>& widths, const int screenWidth) {
  std::vector<int> xs;
  if (widths.empty()) {
    return xs;
  }

  const double total = std::accumulate(widths.begin(), widths.end(), 0.0);
  const double n = static_cast<double>(widths.size());
  if (total <= screenWidth) {
    // The same room between each of them as at either end
    const double gap = (screenWidth - total) / (n + 1.0);
    double left = gap;
    for (const int width : widths) {
      xs.push_back(static_cast<int>(std::lround(left + width / 2.0)));
      left += width + gap;
    }
  } else {
    // Too wide for the screen: their middles spread evenly, from the first's half width in to the last's
    const double first = widths.front() / 2.0;
    const double last = screenWidth - widths.back() / 2.0;
    for (std::size_t i = 0; i < widths.size(); ++i) {
      const double t = widths.size() == 1 ? 0.5 : static_cast<double>(i) / (n - 1.0);
      xs.push_back(static_cast<int>(std::lround(first + (last - first) * t)));
    }
  }

  return xs;
}

} // namespace TroopLayout
