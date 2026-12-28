#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace rpgm {
// Validate array tokens before lookup. With JSON_NOEXCEPTION even contains()
// can terminate on an empty or overflowing index. Object keys have no such limit.
[[nodiscard]] inline std::optional<std::size_t> fieldIndex(std::string_view token, std::size_t size) {
  if (token.empty() || (token.size() > 1 && token.front() == '0')) {
    return std::nullopt;
  }

  std::size_t index{};
  const auto* begin = token.data();
  const auto* end = begin + token.size();
  const auto parsed = std::from_chars(begin, end, index);
  if (parsed.ec != std::errc{} || parsed.ptr != end || index >= size) {
    return std::nullopt;
  }

  return index;
}

using FieldPath = std::vector<std::string>;

[[nodiscard]] inline std::optional<FieldPath> fieldPath(std::string_view pointer) {
  FieldPath path;
  if (!pointer.empty() && pointer.front() != '/') {
    return std::nullopt;
  }

  while (!pointer.empty()) {
    const auto part = pointer.front();
    pointer.remove_prefix(1);
    if (part == '/') {
      path.emplace_back();
    } else if (part == '~') {
      if (pointer.empty() || (pointer.front() != '0' && pointer.front() != '1')) {
        return std::nullopt;
      }

      path.back() += pointer.front() == '0' ? '~' : '/';
      pointer.remove_prefix(1);
    } else {
      path.back() += part;
    }
  }

  return path;
}

[[nodiscard]] inline const nlohmann::ordered_json* fieldChild(const nlohmann::ordered_json& parent, std::string_view key) {
  if (parent.is_array()) {
    const auto index = fieldIndex(key, parent.size());
    return index ? &parent.at(*index) : nullptr;
  }

  const auto child = parent.find(key);
  return child == parent.end() ? nullptr : &*child;
}

[[nodiscard]] inline const nlohmann::ordered_json* databaseField(const nlohmann::ordered_json& document, const FieldPath& path) {
  const auto* node = &document;
  for (const auto& key : path) {
    node = fieldChild(*node, key);
    if (node == nullptr) {
      return nullptr;
    }
  }

  return node;
}

[[nodiscard]] inline const nlohmann::ordered_json* databaseField(const nlohmann::ordered_json& document, std::string_view pointer) {
  // Most lookups during rendering are a single record number or System key.
  if (pointer.starts_with('/') && pointer.find_first_of("/~", 1) == std::string_view::npos) {
    return fieldChild(document, pointer.substr(1));
  }

  const auto path = fieldPath(pointer);
  return path ? databaseField(document, *path) : nullptr;
}

[[nodiscard]] inline bool storableField(const nlohmann::ordered_json& value) {
  if (value.is_number_float()) {
    return std::isfinite(value.get<double>());
  }

  if (value.is_structured()) {
    return std::ranges::all_of(value, storableField);
  }

  return !value.is_discarded() && !value.is_binary();
}

} // namespace rpgm
