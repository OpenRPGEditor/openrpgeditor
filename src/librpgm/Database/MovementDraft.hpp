#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

namespace rpgm {
class MovementDraft {
  using Json = nlohmann::ordered_json;

public:
  [[nodiscard]] static constexpr auto optionNames() {
    return std::array{"repeat", "skippable", "wait"};
  }

  [[nodiscard]] bool load(const Json& route, bool autonomous);

  [[nodiscard]] const Json& record() const {
    return m_route;
  }

  [[nodiscard]] std::uint64_t revision() const {
    return m_revision;
  }

  [[nodiscard]] const Json& steps() const {
    return m_route.at("list");
  }

  [[nodiscard]] const Json& step(int row) const {
    return steps().at(row);
  }

  [[nodiscard]] const Json& parameter(int row, std::size_t index) const {
    return step(row).at("parameters").at(index);
  }

  [[nodiscard]] bool option(std::size_t index) const;
  bool setOption(std::size_t index, bool enabled);
  bool setParameter(int row, std::size_t index, const Json& value);
  bool insert(int row, const Json& steps, int maxSwitch);
  bool erase(int first, int past);
  bool move(int first, int past, int offset);
  [[nodiscard]] Json copy(int first, int past);

private:
  bool changed(bool edited);
  Json m_route;
  std::uint64_t m_revision{};
};
} // namespace rpgm
