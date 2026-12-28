#include "Database/SearchResult.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/ReferenceCatalogue.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

bool rpgm::references::hasEntry(const nlohmann::ordered_json& rows, std::string_view file, int id, int entry) {
  if (id <= 0 || !rows.is_array() || std::cmp_greater_equal(id, rows.size())) {
    return false;
  }

  const auto slot = static_cast<std::size_t>(id);
  const auto& row = rows.at(slot);
  if (catalogueId(row, slot) != id) {
    return false;
  }

  std::string_view field;
  if (file == files::COMMON_EVENTS) {
    if (entry < 0) {
      using Field = SearchResult::CommonField;
      return entry == magic_enum::enum_integer(Field::Name) || entry == magic_enum::enum_integer(Field::Trigger);
    }

    field = "list";
  } else {
    const auto* catalogue = findCatalogue(file, &Catalogue::file);
    if (catalogue == nullptr || entry < 0) {
      return false;
    }

    field = catalogue->field();
  }

  const auto entries = row.find(field);
  return entries != row.end() && entries->is_array() && std::cmp_less(entry, entries->size());
}

bool ReferenceSearchData::sameInput(const nlohmann::ordered_json& left, const nlohmann::ordered_json& right) {
  using Json = nlohmann::ordered_json;
  if (&left == &right) {
    return true;
  }

  // Keep one cursor per nesting level, even for very wide event arrays.
  struct Level {
    Json::const_iterator left;
    Json::const_iterator right;
    Json::const_iterator end;
    bool object;
  };

  std::vector<Level> levels;
  const auto compare = [&levels](const Json& before, const Json& after) {
    // JSON equality coerces 7 and 7.0, but only the integer is a reference ID.
    if (before.type() != after.type()) {
      return false;
    }

    if (!before.is_structured()) {
      return before == after;
    }

    if (before.size() != after.size()) {
      return false;
    }

    levels.push_back({.left = before.begin(), .right = after.begin(), .end = before.end(), .object = before.is_object()});
    return true;
  };

  if (!compare(left, right)) {
    return false;
  }

  while (!levels.empty()) {
    auto& level = levels.back();
    if (level.left == level.end) {
      levels.pop_back();
      continue;
    }

    if (level.object && level.left.key() != level.right.key()) {
      return false;
    }

    const auto& before = *level.left++;
    const auto& after = *level.right++;
    if (!compare(before, after)) {
      return false;
    }
  }

  return true;
}

void ReferenceSearchData::indexRecord(Records& records, SpecialDataParent parent, int id, const nlohmann::ordered_json& row) {
  const auto* catalogue = rpgm::references::findCatalogue(parent, &rpgm::references::Catalogue::parent);
  if (catalogue == nullptr) {
    return;
  }

  const bool effects = catalogue->effects();
  const auto entries = row.find(catalogue->field());
  if (id <= 0 || entries == row.end() || !entries->is_array() || entries->empty()) {
    return;
  }

  const EditStamp::Loading loading;
  auto& record = records[id];
  const auto name = row.find("name");
  record.name = name != row.end() && name->is_string() ? name->get<std::string>() : std::string{};

  const auto read = [&entries](auto& properties) {
    properties.resize(entries->size());
    for (std::size_t slot = 0; slot < entries->size(); ++slot) {
      const auto& entry = entries->at(slot);
      const auto code = entry.find("code");
      const auto target = entry.find("dataId");
      if (code == entry.end() || target == entry.end() || !rpgm::fitsInt(*code) || !rpgm::fitsInt(*target) || *code <= 0 || *target <= 0) {
        continue;
      }

      // Keep the original slot and ignore plugin-specific value operands.
      const nlohmann::ordered_json value{{"code", *code}, {"dataId", *target}};
      value.get_to(properties.at(slot));
    }
  };

  if (effects) {
    read(record.effects);
  } else {
    read(record.traits);
  }
}

SearchResult::SearchResult(int commonId, int step) {
  m_commonEventId = commonId;
  m_step = step;
  m_resultSource = ResultSource::CommonEvent;
}

SearchResult::SearchResult(const int mapId, const int eventId, const int pageIndex) {
  m_eventId = eventId;
  m_mapId = mapId;
  m_page = pageIndex;
  m_resultSource = ResultSource::Event;
}

SearchResult::SearchResult(const int commonEventId, const std::shared_ptr<IEventCommand>& cmd, const int step)
: m_command(cmd) {
  m_commonEventId = commonEventId;
  m_step = step;
  m_resultSource = ResultSource::CommonEvent;
}

SearchResult::SearchResult(const int mapId, const int eventId, const std::shared_ptr<IEventCommand>& cmd, const int pageIndex, const int step)
: m_command(cmd) {
  m_eventId = eventId;
  m_mapId = mapId;
  m_page = pageIndex;
  m_step = step;
  m_resultSource = ResultSource::Event;
}

SearchResult::SearchResult(SpecialDataParent type, int parentId, int dataId) {
  m_type = type;
  m_parentId = parentId;
  m_dataId = dataId;
  m_resultSource = ResultSource::Special;
}

namespace {
MapInfo* loadedSearchMap(int id) {
  auto* db = Database::instance();
  auto* info = db && db->mapInfos && id > 0 ? db->mapInfos->map(id) : nullptr;
  return info && info->mapLoaded() ? info : nullptr;
}
} // namespace

Event* SearchResult::getEvent() const {
  if (!isCurrent()) {
    return nullptr;
  }

  if (m_data) {
    if (auto map = m_data->maps.find(m_mapId); map != m_data->maps.end()) {
      if (!map->second.events) {
        return nullptr;
      }
      auto& events = *map->second.events;
      const auto it = events.find(m_eventId);
      return it == events.end() ? nullptr : &it->second;
    }
  }
  auto* info = loadedSearchMap(m_mapId);
  return info ? info->event(m_eventId) : nullptr;
}

CommonEvent* SearchResult::getCommonEvent() const {
  auto* db = Database::instance();
  if (!isCurrent() || m_commonEventId <= 0) {
    return nullptr;
  }
  auto* common = m_data && m_data->commonEvents ? m_data->commonEvents.get() : db->commonEvents ? &*db->commonEvents : nullptr;
  return common ? common->event(m_commonEventId) : nullptr;
}

SearchResult SearchResult::forNavigation() const {
  if (!m_data) {
    return *this;
  }

  auto result = *this;
  result.m_data = std::make_shared<ReferenceSearchData>();
  const auto& source = result.m_data;
  source->owner = m_data->owner;
  switch (m_resultSource) {
  case ResultSource::Event:
    if (const auto map = m_data->maps.find(m_mapId); map != m_data->maps.end()) {
      source->maps.insert(*map);
    }

    break;
  case ResultSource::CommonEvent:
    source->commonEvents = m_data->commonEvents;
    break;
  case ResultSource::Special:
    if (const auto group = m_data->records.find(m_type); group != m_data->records.end()) {
      source->records.insert(*group);
    }

    break;
  }

  return result;
}

std::optional<SearchResult::Property> SearchResult::property(int target, SearchType type) const {
  if (m_resultSource != ResultSource::Special || !isCurrent() || m_parentId <= 0 || m_dataId < 0) {
    return {};
  }

  const auto read = [&](const std::string& name, auto& values) -> std::optional<Property> {
    const auto slot = static_cast<std::size_t>(m_dataId);
    if (slot >= values.size()) {
      return {};
    }

    auto& value = values.at(slot);
    if (!value.hasReference(target, type)) {
      return {};
    }

    return Property{.name = name, .code = value.code()};
  };

  if (m_data && m_data->records.contains(m_type)) {
    const auto& records = m_data->records.at(m_type);
    const auto* catalogue = rpgm::references::findCatalogue(m_type, &rpgm::references::Catalogue::parent);
    if (!records || catalogue == nullptr || !records->contains(m_parentId)) {
      return {};
    }

    auto& record = records->at(m_parentId);
    return catalogue->effects() ? read(record.name, record.effects) : read(record.name, record.traits);
  }

  const auto lookup = [&](auto& rows) -> std::optional<Property> {
    const auto found = std::ranges::find_if(rows, [&](const auto& record) {
      return record.id() == m_parentId;
    });
    if (found == rows.end()) {
      return {};
    }

    if constexpr (requires { found->effects(); }) {
      return read(found->name(), found->effects());
    } else {
      return read(found->name(), found->traits());
    }
  };

  auto* db = Database::instance();
  switch (m_type) {
  case SpecialDataParent::Skills:
    return db->skills ? lookup(db->skills->skills()) : std::nullopt;
  case SpecialDataParent::Items:
    return db->items ? lookup(db->items->items()) : std::nullopt;
  case SpecialDataParent::Actors:
    return db->actors ? lookup(db->actors->actorList()) : std::nullopt;
  case SpecialDataParent::Classes:
    return db->classes ? lookup(db->classes->classes()) : std::nullopt;
  case SpecialDataParent::Weapon:
    return db->weapons ? lookup(db->weapons->weapons()) : std::nullopt;
  case SpecialDataParent::Armor:
    return db->armors ? lookup(db->armors->armors()) : std::nullopt;
  case SpecialDataParent::Enemies:
    return db->enemies ? lookup(db->enemies->enemies()) : std::nullopt;
  case SpecialDataParent::States:
    return db->states ? lookup(db->states->states()) : std::nullopt;
  case SpecialDataParent::Equip:
    return {};
  }

  return {};
}

int SearchResult::getTile() const {
  const auto* event = getEvent();
  if (!event) {
    return -1;
  }
  const auto tile = [&](int width, int height) {
    if (event->x() < 0 || event->y() < 0 || event->x() >= width || event->y() >= height) {
      return -1;
    }
    const auto index = static_cast<std::int64_t>(event->y()) * width + event->x();
    return index <= std::numeric_limits<int>::max() ? static_cast<int>(index) : -1;
  };
  if (m_data) {
    if (const auto map = m_data->maps.find(m_mapId); map != m_data->maps.end()) {
      return tile(map->second.width, map->second.height);
    }
  }
  auto* info = loadedSearchMap(m_mapId);
  return info ? tile(info->map()->width(), info->map()->height()) : -1;
}
