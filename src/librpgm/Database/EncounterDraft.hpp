#pragma once

#include "Database/Map.hpp"
#include <array>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <utility>

namespace rpgm {
// Keep the imported record alongside the representable values. A fallback
// displayed for an omitted or oversized field is not an edit to that field.
class EncounterDraft {
  using Json = nlohmann::ordered_json;

public:
  void create(int troop) {
    load({{"troopId", troop}, {"weight", DEFAULT_WEIGHT}, {"regionSet", Json::array()}});
  }

  void load(const Json& entry) {
    m_source = entry;
    m_original.load(entry, DEFAULT_WEIGHT);
  }

  [[nodiscard]] const Map::Encounter& original() const {
    return m_original;
  }

  [[nodiscard]] const auto& regionIds() {
    return m_original.regionSet();
  }

  template <std::size_t Count>
  [[nodiscard]] Json updated(int troop, int weight, bool limited, const std::array<int, Count>& before, const std::array<int, Count>& after) const {
    auto next = m_source;
    if (troop != m_original.troopId()) {
      next.update({{"troopId", troop}});
    }

    if (weight != m_original.weight()) {
      next.update({{"weight", weight}});
    }

    const auto* prior = regions();
    if (!limited) {
      if (prior != nullptr && !prior->empty()) {
        next.update({{"regionSet", Json::array()}});
      }

      return next;
    }

    if (before == after && prior != nullptr && !prior->empty()) {
      return next;
    }

    auto ids = Json::array();
    for (std::size_t index = 0; index < after.size(); ++index) {
      // Region zero matches unpainted tiles in both engines. Retain it and
      // other imported values whenever their slot was left alone.
      if (prior != nullptr && index < prior->size() && before.at(index) == after.at(index)) {
        ids.push_back(prior->at(index));
      } else if (after.at(index) > 0) {
        ids.push_back(after.at(index));
      }
    }

    if (prior != nullptr) {
      for (auto index = after.size(); index < prior->size(); ++index) {
        ids.push_back(prior->at(index));
      }
    }

    next.update({{"regionSet", std::move(ids)}});
    return next;
  }

private:
  [[nodiscard]] const Json* regions() const {
    const auto ids = m_source.find("regionSet");
    return ids != m_source.end() && ids->is_array() ? &*ids : nullptr;
  }

  static constexpr int DEFAULT_WEIGHT = 5;
  Json m_source;
  Map::Encounter m_original;
};
} // namespace rpgm
