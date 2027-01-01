#pragma once

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
struct MapState;

class CharacterTargets {
public:
  static constexpr int PLAYER = -1;
  static constexpr int THIS_EVENT = 0;

  void setMap(const MapState* map, const nlohmann::ordered_json& draft);

  [[nodiscard]] bool hasMap() const noexcept {
    return m_map != nullptr;
  }

  using Choices = std::vector<std::pair<int, std::string>>;
  [[nodiscard]] Choices choices(bool player, std::optional<int> selected = {}) const;

private:
  const MapState* m_map{};
  int m_id{};
  std::optional<std::string> m_name;
};
} // namespace editor
