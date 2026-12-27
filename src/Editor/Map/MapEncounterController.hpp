#ifndef ORE_MAP_ENCOUNTER_CONTROLLER_HPP
#define ORE_MAP_ENCOUNTER_CONTROLLER_HPP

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
      m_entry = {{"troopId", defaultTroop}, {"weight", 5}, {"regionSet", Json::array()}};
    } else {
      const auto index = static_cast<std::size_t>(row);
      if (!entries.is_array() || index >= entries.size() || !entries.at(index).is_object()) {
        return false;
      }

      m_entry = entries.at(index);
    }

    m_row = row;
    m_original = {};
    const auto ids = m_entry.find("regionSet");
    m_restricted = ids != m_entry.end() && ids->is_array() && !ids->empty();
    m_retained = m_restricted && ids->size() > m_original.size();
    if (m_restricted) {
      for (std::size_t index = 0; index < m_original.size() && index < ids->size(); ++index) {
        const auto& id = ids->at(index);
        if (id.is_number_integer() && id >= 0 && id <= 255) {
          m_original.at(index) = id.get<int>();
        }

        m_retained = m_retained || m_original.at(index) == 0;
      }
    }

    return true;
  }

  [[nodiscard]] const Json& entry() const {
    return m_entry;
  }

  [[nodiscard]] const Regions& regions() const {
    return m_original;
  }

  [[nodiscard]] bool restricted() const {
    return m_restricted;
  }

  [[nodiscard]] bool modified(int troop, int weight, bool limited, const Regions& values) const {
    return !m_entry.contains("troopId") || m_entry.at("troopId") != troop || !m_entry.contains("weight") || m_entry.at("weight") != weight || limited != m_restricted ||
           (limited && values != m_original);
  }

  [[nodiscard]] bool valid(int troop, bool limited, const Regions& values) const {
    return troop > 0 && (!limited || m_retained || std::ranges::any_of(values, [](int id) {
             return id > 0;
           }));
  }

  int commit(Json& entries, int troop, int weight, bool limited, const Regions& values) const {
    auto next = m_entry;
    next.update({{"troopId", troop}, {"weight", weight}});
    auto ids = Json::array();
    if (limited) {
      const auto* prior = m_restricted ? &m_entry.at("regionSet") : nullptr;
      for (std::size_t index = 0; index < values.size(); ++index) {
        // An imported zero matches unpainted tiles in MV and MZ. Only unused slots
        // and positive IDs explicitly cleared by the user should disappear.
        if (prior != nullptr && index < prior->size() && values.at(index) == m_original.at(index)) {
          ids.push_back(prior->at(index));
        } else if (values.at(index) > 0) {
          ids.push_back(values.at(index));
        }
      }

      if (prior != nullptr) {
        for (auto index = values.size(); index < prior->size(); ++index) {
          ids.push_back(prior->at(index));
        }
      }
    }

    next.update({{"regionSet", std::move(ids)}});
    if (m_row < 0) {
      entries.push_back(std::move(next));
      return static_cast<int>(entries.size()) - 1;
    }

    entries.at(static_cast<std::size_t>(m_row)) = std::move(next);
    return m_row;
  }

private:
  Json m_entry;
  Regions m_original{};
  int m_row{-1};
  bool m_restricted{};
  bool m_retained{};
};
} // namespace editor

#endif
