#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <vector>

namespace rpgm {
class MovementDraft {
  using Json = nlohmann::ordered_json;

public:
  [[nodiscard]] static constexpr auto optionNames() {
    return std::array{"repeat", "skippable", "wait"};
  }

  [[nodiscard]] bool load(const Json& route, bool autonomous);

  void restore(const MovementDraft& snapshot);

  [[nodiscard]] bool operator==(const MovementDraft& other) const {
    return m_sources == other.m_sources && m_route == other.m_route;
  }

  // Forced routes have separate display rows. Track their original slots
  // through edits without adding editor-only keys to the engine records.
  [[nodiscard]] const std::vector<std::optional<std::size_t>>& sources() const {
    return m_sources;
  }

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
  Json m_route;
  std::vector<std::optional<std::size_t>> m_sources;
  std::uint64_t m_revision{};
};
} // namespace rpgm
