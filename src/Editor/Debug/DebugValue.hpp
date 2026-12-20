#pragma once
#include "glacier/widgets/views/TableView.hpp"
#include <cmath>
#include <nlohmann/json.hpp>

namespace editor::debug {
using Json = nlohmann::json;

inline bool editable(const Json& value) {
  return value.is_number() || value.is_boolean() || value.is_string();
}

inline Json number(std::string_view input) {
  auto value = Json::parse(input, nullptr, false);
  if (!value.is_number()) {
    return nullptr;
  }

  const auto n = value.get<double>();
  if (!std::isfinite(n)) {
    return nullptr;
  }

  if (std::floor(n) == n && std::abs(n) < 9e15) {
    return static_cast<long long>(n);
  }

  return n;
}

inline Json edited(const Json& original, std::string_view text) {
  if (original.is_boolean()) {
    return !original.get<bool>();
  }

  if (original.is_string()) {
    return std::string(text);
  }

  return original.is_number() ? number(text) : Json(nullptr);
}

inline std::optional<glacier::Color> color(const Json& value) {
  std::optional<glacier::Color> color;
  if (value.is_number()) {
    color = glacier::Color{.55f, .78f, 1};
  } else if (value.is_boolean()) {
    color = glacier::Color{.95f, .65f, .40f};
  } else if (value.is_string()) {
    color = glacier::Color{.8f, .86f, .55f};
  }

  return color;
}

inline void colorize(glacier::TableView& table, int row, int col, const Json& value) {
  table.setCellRuns(row, col, {{std::string(table.cellText(row, col)), color(value)}});
}

inline Json variable(const Json& values, int id) {
  if (!values.is_array() || id < 1) {
    return nullptr;
  }

  if (id >= int(values.size())) {
    return 0;
  }

  const auto& v = values[id];
  const auto tag = v.find("__type");
  if (v.is_null() || (tag != v.end() && *tag == "undefined")) {
    return 0;
  }

  return v;
}
} // namespace editor::debug
