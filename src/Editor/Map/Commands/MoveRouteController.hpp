#pragma once

#include "Database/MovementDraft.hpp"
#include "Editor/Map/Commands/RoutePointPriv.hpp"
#include <cstddef>
#include <cstdint>
#include <deque>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>

namespace editor {
class MoveRouteController {
  using Json = nlohmann::ordered_json;

public:
  struct Selection {
    int row{};
    int anchor{};
    std::optional<RoutePoint> start;
  };

  [[nodiscard]] bool open(const Json& route, std::optional<int> target);
  void record(Selection selection);
  [[nodiscard]] std::optional<Selection> restore(bool redo);

  [[nodiscard]] bool canUndo() const {
    return m_current > 0;
  }

  [[nodiscard]] bool canRedo() const {
    return m_current + 1 < m_history.size();
  }

  [[nodiscard]] bool modified() const {
    return !m_history.empty() && m_history.at(m_current).modified;
  }

  rpgm::MovementDraft draft;
  int target{};

private:
  struct Revision {
    rpgm::MovementDraft route;
    Selection selection;
    int target{};
    bool modified{};
  };

  std::deque<Revision> m_history;
  std::size_t m_current{};
  std::uint64_t m_recorded{};
  rpgm::MovementDraft m_original;
  std::optional<int> m_initialTarget;
};
} // namespace editor
