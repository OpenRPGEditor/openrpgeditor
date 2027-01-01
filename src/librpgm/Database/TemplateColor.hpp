#ifndef RPGM_DATABASE_TEMPLATE_COLOR_HPP
#define RPGM_DATABASE_TEMPLATE_COLOR_HPP

#include "Database/Template.hpp"
#include <algorithm>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

namespace rpgm {
class TemplateColor {
  using Json = nlohmann::ordered_json;
  using Type = Template::TemplateType;

public:
  static constexpr std::size_t CHANNELS = 4;
  static constexpr int MAXIMUM = 255;

  [[nodiscard]] static constexpr bool supports(Type type) {
    return type == Type::Tint || type == Type::Flash;
  }

  [[nodiscard]] static constexpr int minimum(Type type, std::size_t channel) {
    return type == Type::Tint && channel < CHANNELS - 1 ? -MAXIMUM : 0;
  }

  // A single edit must not normalize the other imported channels.
  [[nodiscard]] static Json edited(Type type, Json values, std::size_t channel, int value) {
    if (!supports(type) || channel >= CHANNELS || (!values.is_null() && !values.is_array())) {
      return nullptr;
    }

    while (values.size() < CHANNELS) {
      values.push_back(0);
    }

    values.at(channel) = std::clamp(value, minimum(type, channel), MAXIMUM);
    return values;
  }

  // Keep extension parameters beyond the engine's four color channels.
  [[nodiscard]] static Json parameters(Type type, Json values) {
    if (!supports(type)) {
      return values;
    }

    if (!values.is_array()) {
      values = Json::array();
    }

    while (values.size() < CHANNELS) {
      values.push_back(0);
    }

    for (std::size_t channel = 0; channel < CHANNELS; ++channel) {
      auto& value = values.at(channel);
      const auto low = minimum(type, channel);
      if (!value.is_number_integer()) {
        value = 0;
      } else if (value < low) {
        value = low;
      } else if (value > MAXIMUM) {
        value = MAXIMUM;
      }
    }

    return values;
  }
};
} // namespace rpgm

#endif
