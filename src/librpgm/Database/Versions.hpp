#pragma once

#include <array>
#include <string_view>

using std::string_view_literals::operator""sv;
// clang-format off
static constexpr std::array KNOWN_RPG_MV_VERSIONS = {
  "RPGMV 1.0.0"sv,
  "RPGMV 1.6.1"sv,
  "RPGMV 1.6.2"sv,
  "RPGMV 1.6.3"sv,
};

static constexpr std::array KNOWN_RPG_MZ_VERSIONS = {
  "RPGMZ 1.0.0"sv,
  "RPGMZ 1.0.2"sv,
  "RPGMZ 1.1.0"sv,
  "RPGMZ 1.1.1"sv,
  "RPGMZ 1.2.0"sv,
  "RPGMZ 1.2.1"sv,
  "RPGMZ 1.3.0"sv,
  "RPGMZ 1.3.1"sv,
  "RPGMZ 1.3.2"sv,
  "RPGMZ 1.4.0"sv,
  "RPGMZ 1.4.3"sv,
  "RPGMZ 1.4.4"sv,
  "RPGMZ 1.5.0"sv,
  "RPGMZ 1.6.0"sv,
  "RPGMZ 1.7.0"sv,
  "RPGMZ 1.8.0"sv,
  "RPGMZ 1.8.1"sv,
  "RPGMZ 1.9.0"sv,
  "RPGMZ 1.10.0"sv,
};

// clang-format on