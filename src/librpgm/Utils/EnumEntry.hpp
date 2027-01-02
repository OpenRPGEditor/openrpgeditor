#pragma once

#include <string>

namespace rpgm {
struct EnumEntry {
  int value{};
  std::string name;
  std::string source;
  std::string detail;
  std::string identifier;

  [[nodiscard]] std::string label() const;
  [[nodiscard]] std::string description() const;
};
} // namespace rpgm
