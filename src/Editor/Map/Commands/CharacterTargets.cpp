#include "Database/JsonInteger.hpp"
#include "Editor/Map/Commands/CharacterTargetsPriv.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <utility>

namespace editor {
void CharacterTargets::setMap(const MapState* map, const nlohmann::ordered_json& draft) {
  m_map = map;
  m_id = THIS_EVENT;
  m_name.reset();
  const auto id = draft.find("id");
  if (map == nullptr || id == draft.end()) {
    return;
  }

  const auto slot = rpgm::wholeNumber(*id);
  if (!slot || *slot <= THIS_EVENT) {
    return;
  }

  m_id = *slot;
  const auto name = draft.find("name");
  if (name != draft.end() && name->is_string()) {
    m_name = name->get<std::string>();
  }
}

CharacterTargets::Choices CharacterTargets::choices(bool player, std::optional<int> selected) const {
  Choices result;
  if (player) {
    result.emplace_back(PLAYER, glacier::tr("Player"));
  }

  result.emplace_back(THIS_EVENT, glacier::tr("This Event"));
  if (m_map != nullptr) {
    // The interpreter addresses array slots, including holes, regardless of the stored event ID.
    const auto& events = m_map->eventRecords();
    for (std::size_t slot = 1; slot < events.size() && std::in_range<int>(slot); ++slot) {
      const int id = static_cast<int>(slot);
      const auto& event = events.at(slot);
      if (id == m_id && m_name) {
        result.emplace_back(id, std::format("{:03}: {}", id, *m_name));
      } else if (event.is_object()) {
        const auto name = event.find("name");
        const auto* text = name == event.end() ? nullptr : name->get_ptr<const std::string*>();
        result.emplace_back(id, std::format("{:03}: {}", id, text != nullptr ? *text : std::string{}));
      }
    }

    if (m_name && std::cmp_greater_equal(m_id, events.size())) {
      result.emplace_back(m_id, std::format("{:03}: {}", m_id, *m_name));
    }
  }

  if (selected && std::ranges::find(result, *selected, &Choices::value_type::first) == result.end()) {
    result.emplace_back(*selected, glacier::trFormat("Event {}", *selected));
  }

  return result;
}
} // namespace editor
