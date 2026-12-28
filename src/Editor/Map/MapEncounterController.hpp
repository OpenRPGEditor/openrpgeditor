#ifndef ORE_MAP_ENCOUNTER_CONTROLLER_HPP
#define ORE_MAP_ENCOUNTER_CONTROLLER_HPP

#include "Database/EncounterDraft.hpp"
#include "Database/Map.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <utility>

namespace editor {
class MapEncounterController {
public:
  using Json = nlohmann::ordered_json;
  using Regions = std::array<int, 3>;

  bool begin(const Json& entries, int row, int defaultTroop) {
    if (row < 0) {
      m_draft.create(defaultTroop);
    } else {
      const auto index = static_cast<std::size_t>(row);
      if (!entries.is_array() || index >= entries.size() || !entries.at(index).is_object()) {
        return false;
      }

      m_draft.load(entries.at(index));
    }

    m_row = row;
    m_original = {};
    const auto& ids = m_draft.regionIds();
    m_restricted = !ids.empty();
    m_retained = ids.size() > m_original.size();
    for (std::size_t index = 0; index < m_original.size() && index < ids.size(); ++index) {
      const int id = ids.at(index);
      if (id > 0 && id <= 255) {
        m_original.at(index) = id;
      } else {
        m_retained = true;
      }
    }

    return true;
  }

  [[nodiscard]] const Map::Encounter& entry() const {
    return m_draft.original();
  }

  [[nodiscard]] const Regions& regions() const {
    return m_original;
  }

  [[nodiscard]] bool restricted() const {
    return m_restricted;
  }

  [[nodiscard]] bool modified(int troop, int weight, bool limited, const Regions& values) const {
    return entry().troopId() != troop || entry().weight() != weight || limited != m_restricted || (limited && values != m_original);
  }

  [[nodiscard]] bool valid(int troop, bool limited, const Regions& values) const {
    return troop > 0 && (!limited || m_retained || std::ranges::any_of(values, [](int id) {
             return id > 0;
           }));
  }

  int commit(Json& entries, int troop, int weight, bool limited, const Regions& values) const {
    auto next = m_draft.updated(troop, weight, limited, m_original, values);
    if (m_row < 0) {
      entries.push_back(std::move(next));
      return static_cast<int>(entries.size()) - 1;
    }

    entries.at(static_cast<std::size_t>(m_row)) = std::move(next);
    return m_row;
  }

private:
  rpgm::EncounterDraft m_draft;
  Regions m_original{};
  int m_row{-1};
  bool m_restricted{};
  bool m_retained{};
};
} // namespace editor

#endif
