#ifndef ORE_EDITOR_MAP_EVENT_PREVIEW_PAGES_HPP
#define ORE_EDITOR_MAP_EVENT_PREVIEW_PAGES_HPP

#include "Database/DatabaseDocuments.hpp"

#include "Database/DatabaseFiles.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace editor {
// A new game starts with no items, all switches off, variables at zero and
// the valid starting party. Previewing a map does not run its event lists.
class EventPreviewPages {
  using Json = nlohmann::ordered_json;

public:
  enum class Kind : std::uint8_t {
    Switch,
    Variable,
  };

  struct Entry {
    std::string name;
    std::int64_t value{};
  };

  struct State {
    std::vector<Entry> switches;
    std::vector<Entry> variables;

    [[nodiscard]] const std::vector<Entry>& entries(Kind kind) const {
      return kind == Kind::Switch ? switches : variables;
    }
  };

  [[nodiscard]] std::shared_ptr<const State> state() const {
    return m_state;
  }

  bool setValue(Kind kind, std::size_t id, std::int64_t value) {
    auto& entries = kind == Kind::Switch ? m_state->switches : m_state->variables;
    if (id == 0 || id >= entries.size() || (kind == Kind::Switch && value != 0 && value != 1) || entries.at(id).value == value) {
      return false;
    }

    entries.at(id).value = value;
    return true;
  }

  explicit EventPreviewPages(rpgm::DatabaseDocuments* documents) {
    if (documents == nullptr) {
      return;
    }

    const auto& directory = documents->directory();
    const auto& system = documents->value(directory / rpgm::files::SYSTEM);
    const auto loadNames = [&system](const char* key, std::vector<Entry>& entries) {
      const auto labels = system.find(key);
      if (labels == system.end() || !labels->is_array()) {
        return;
      }

      entries.reserve(labels->size());
      for (const auto& label : *labels) {
        entries.push_back({.name = label.is_string() ? label.get<std::string>() : std::string{}});
      }
    };

    loadNames("switches", m_state->switches);
    loadNames("variables", m_state->variables);
    const auto party = system.find("partyMembers");
    if (party == system.end() || !party->is_array() || party->empty()) {
      return;
    }

    const auto& actors = documents->value(directory / rpgm::files::ACTORS);
    if (!actors.is_array()) {
      return;
    }

    for (const auto& member : *party) {
      if (member.is_number_integer() && member > 0 && member < actors.size() && actors.at(member.get<size_t>()).is_object()) {
        m_party.push_back(member.get<size_t>());
      }
    }
  }

  // Index by event ID, so inserting a sparse event leaves other rows intact.
  [[nodiscard]] int page(int id) const {
    if (id == 0) {
      return 0;
    }

    return id > 0 && static_cast<std::size_t>(id) < m_pages.size() ? m_pages.at(static_cast<std::size_t>(id)) : -1;
  }

  int select(int id, const Json& event) {
    if (id <= 0) {
      return 0;
    }

    if (static_cast<std::size_t>(id) >= m_pages.size()) {
      m_pages.resize(static_cast<std::size_t>(id) + 1, -1);
    }

    int& selected = m_pages.at(static_cast<std::size_t>(id));
    selected = -1;
    const auto pages = event.find("pages");
    if (pages == event.end() || !pages->is_array()) {
      return selected;
    }

    for (size_t count = pages->size(); count > 0; --count) {
      if (eligible(pages->at(count - 1))) {
        selected = static_cast<int>(count - 1);
        break;
      }
    }

    return selected;
  }

private:
  [[nodiscard]] bool eligible(const Json& page) const {
    if (!page.is_object()) {
      return false;
    }

    const auto conditions = page.find("conditions");
    if (conditions == page.end()) {
      return true;
    }

    if (!conditions->is_object()) {
      return false;
    }

    const auto required = [&](const char* key) {
      const auto flag = conditions->find(key);
      return flag != conditions->end() && (*flag == true || (flag->is_number_integer() && *flag != 0));
    };

    const auto value = [&](const char* key, Kind kind) -> std::int64_t {
      const auto id = conditions->find(key);
      const auto& entries = m_state->entries(kind);
      if (id == conditions->end() || !id->is_number_integer() || *id <= 0 || *id >= entries.size()) {
        return 0;
      }

      return entries.at(id->get<std::size_t>()).value;
    };

    if ((required("switch1Valid") && value("switch1Id", Kind::Switch) == 0) || (required("switch2Valid") && value("switch2Id", Kind::Switch) == 0) || required("selfSwitchValid") ||
        required("itemValid")) {
      return false;
    }

    if (required("variableValid")) {
      const auto minimum = conditions->find("variableValue");
      if (minimum == conditions->end() || !minimum->is_number() || *minimum > value("variableId", Kind::Variable)) {
        return false;
      }
    }

    if (required("actorValid")) {
      const auto actor = conditions->find("actorId");
      if (actor == conditions->end() || !actor->is_number_integer() || *actor <= 0 || !std::ranges::contains(m_party, actor->get<size_t>())) {
        return false;
      }
    }

    return true;
  }

  std::shared_ptr<State> m_state = std::make_shared<State>();
  std::vector<size_t> m_party;
  std::vector<int> m_pages;
};
} // namespace editor

#endif
