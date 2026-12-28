#pragma once

#include "Database/EventCode.hpp"
#include <cstdint>
#include <nlohmann/json_fwd.hpp>
#include <span>

namespace rpgm {
struct MovementParameters {
  enum class Kind : std::uint8_t {
    Integer,
    SwitchId,
    Text,
    Sound,
  };

  struct Field {
    Kind kind{};
    int minimum{};
    int maximum{};
    int initial{};

    [[nodiscard]] int upperBound(int maxSwitch) const {
      return kind == Kind::SwitchId ? maxSwitch : maximum;
    }
  };

  std::span<const Field> fields;

  [[nodiscard]] static MovementParameters forCode(EventCode code);
  [[nodiscard]] nlohmann::ordered_json defaults() const;
  [[nodiscard]] bool editable(const nlohmann::ordered_json& parameters, int maxSwitch) const;
};
} // namespace rpgm
