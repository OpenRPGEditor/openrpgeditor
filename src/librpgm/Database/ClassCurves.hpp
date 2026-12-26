#ifndef RPGM_DATABASE_CLASS_CURVES_HPP
#define RPGM_DATABASE_CLASS_CURVES_HPP

#include <array>
#include <cstddef>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

namespace rpgm::curves {
using Json = nlohmann::ordered_json;
using Levels = std::array<int, 99>;
using Parameters = std::array<Levels, 8>;
using Experience = std::array<int, 4>;
inline constexpr Experience DEFAULT_EXPERIENCE{30, 20, 30, 30};

inline int number(const Json& row, std::size_t index, int fallback) {
  if (!row.is_array() || index >= row.size()) {
    return fallback;
  }

  const auto& value = row.at(index);
  return value.is_number_integer() && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max() ? value.get<int>() : fallback;
}

inline Experience experience(const Json& row, Experience defaults = DEFAULT_EXPERIENCE) {
  for (std::size_t index = 0; index < defaults.size(); ++index) {
    defaults.at(index) = number(row, index, defaults.at(index));
  }

  return defaults;
}

inline Parameters parameters(const Json& rows) {
  Parameters result{};
  if (rows.is_array()) {
    for (std::size_t index = 0; index < result.size() && index < rows.size(); ++index) {
      auto& levels = result.at(index);
      for (std::size_t slot = 0; slot < levels.size(); ++slot) {
        levels.at(slot) = number(rows.at(index), slot + 1, 0);
      }
    }
  }

  return result;
}

// Patch only edited cells. Imported projects can have short rows, nonstandard
// level-zero sentinels and extra plugin columns or parameter types.
inline Json writeParameters(Json rows, const Parameters& values) {
  if (!rows.is_array()) {
    rows = Json::array();
  }

  auto& table = rows.get_ref<Json::array_t&>();
  for (std::size_t index = 0; index < values.size(); ++index) {
    const auto& levels = values.at(index);
    for (std::size_t slot = 0; slot < levels.size(); ++slot) {
      const auto level = slot + 1;
      const auto previous = index < table.size() ? number(table.at(index), level, 0) : 0;
      if (previous == levels.at(slot)) {
        continue;
      }

      if (index >= table.size()) {
        table.resize(index + 1, Json::array());
      }

      auto& row = table.at(index);
      if (!row.is_array()) {
        row = Json::array();
      }

      auto& cells = row.get_ref<Json::array_t&>();
      if (level >= cells.size()) {
        cells.resize(level + 1, 0);
      }

      cells.at(level) = levels.at(slot);
    }
  }

  return rows;
}

inline Json writeExperience(Json row, const Experience& values, const Experience& defaults = DEFAULT_EXPERIENCE) {
  if (!row.is_array()) {
    return values;
  }

  auto& cells = row.get_ref<Json::array_t&>();
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (values.at(index) == number(row, index, defaults.at(index))) {
      continue;
    }

    while (cells.size() <= index) {
      cells.emplace_back(defaults.at(cells.size()));
    }

    cells.at(index) = values.at(index);
  }

  return row;
}
} // namespace rpgm::curves

#endif
