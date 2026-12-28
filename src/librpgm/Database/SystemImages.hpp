#pragma once

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace rpgm {
class SystemImages {
  using Json = nlohmann::ordered_json;

public:
  struct Names {
    std::string first;
    std::string second;
  };

  explicit SystemImages(bool title)
  : m_first(title ? "title1Name" : "battleback1Name")
  , m_second(title ? "title2Name" : "battleback2Name") {}

  [[nodiscard]] bool contains(std::string_view field) const {
    return field == m_first || field == m_second;
  }

  [[nodiscard]] bool valid(const Json& system) const {
    const auto validName = [&system](const char* key) {
      const auto name = system.find(key);
      return name == system.end() || name->is_string();
    };

    return system.is_object() && validName(m_first) && validName(m_second);
  }

  [[nodiscard]] std::optional<Names> read(const Json& system) const {
    if (!valid(system)) {
      return std::nullopt;
    }

    return Names{.first = system.value(m_first, std::string{}), .second = system.value(m_second, std::string{})};
  }

  [[nodiscard]] bool write(Json& system, const Names& names) const {
    if (!valid(system)) {
      return false;
    }

    // Blank projects omit unused layers. Only clear a name if it was present.
    const auto assign = [&system](const char* key, const std::string& name) {
      if (const auto value = system.find(key); value != system.end()) {
        *value = name;
      } else if (!name.empty()) {
        system.emplace(key, name);
      }
    };

    assign(m_first, names.first);
    assign(m_second, names.second);
    return true;
  }

private:
  const char* m_first;
  const char* m_second;
};
} // namespace rpgm
