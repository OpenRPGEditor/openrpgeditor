#include "Database/SearchResult.hpp"
#include "Database/ClassLearnings.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommonEvent.hpp"
#include "Database/CommonEvents.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Event.hpp"
#include "Database/EventPage.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/Map.hpp"
#include "Database/ReferenceCatalogue.hpp"
#include "Database/Troop.hpp"
#include "Database/Troops.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using Json = nlohmann::ordered_json;

const Json& field(const Json& row, std::string_view key) {
  static const Json missing;
  const auto it = row.find(key);
  return it == row.end() ? missing : *it;
}

int integer(const Json& row, std::string_view key, int fallback = 0) {
  const auto& value = field(row, key);
  return rpgm::fitsInt(value) ? value.get<int>() : fallback;
}

std::string name(const Json& row) {
  const auto& value = field(row, "name");
  return value.is_string() ? value.get<std::string>() : std::string{};
}
} // namespace

ReferenceSearchData::MapLinks ReferenceSearchData::MapLinks::read(const Json& row) {
  MapLinks links;
  links.tileset = integer(row, "tilesetId", 0);
  const auto& encounters = field(row, "encounterList");
  if (encounters.is_array()) {
    links.troops.reserve(encounters.size());
    for (const auto& entry : encounters) {
      links.troops.push_back(integer(entry, "troopId", 0));
    }
  }

  return links;
}

ReferenceSearchData::MapLinks ReferenceSearchData::MapLinks::read(const Map& map) {
  MapLinks links;
  links.tileset = map.tilesetId();
  links.troops.reserve(map.encounterList().size());
  for (const auto& entry : map.encounterList()) {
    links.troops.push_back(entry.troopId());
  }

  return links;
}

int ReferenceSearchData::recordId(SearchType type, const nlohmann::ordered_json& row, std::size_t slot) {
  // ActorDocument identifies imported actors by slot, even when the ID is absent.
  if (type == SearchType::Actor) {
    return row.is_object() && std::in_range<int>(slot) ? static_cast<int>(slot) : 0;
  }

  return rpgm::catalogueId(row, slot);
}

void ReferenceSearchData::indexNames(std::map<int, std::string>& names, SearchType type, const nlohmann::ordered_json& data) {
  const bool system = type == SearchType::Switch || type == SearchType::ConditionSwitchOFF || type == SearchType::Variable;
  const auto& rows = system ? field(data, type == SearchType::Variable ? "variables" : "switches") : data;
  if (!rows.is_array()) {
    return;
  }

  names.clear();
  for (std::size_t slot = 1; slot < rows.size() && std::in_range<int>(slot); ++slot) {
    const auto& row = rows.at(slot);
    if (system && row.is_string()) {
      names.emplace(static_cast<int>(slot), row.get<std::string>());
    } else if (const int id = recordId(type, row, slot); id > 0) {
      names.emplace(id, name(row));
    }
  }
}

void ReferenceSearchData::indexEvent(Events& events, std::size_t slot, const nlohmann::ordered_json& row, bool namesOnly) {
  if (slot == 0 || !std::in_range<int>(slot)) {
    return;
  }

  // Map events are addressed by their array slot, even if the saved ID differs.
  const EditStamp::Loading loading;
  const int id = static_cast<int>(slot);
  if (!row.is_object()) {
    events.erase(id);
    return;
  }

  auto& event = events[id];
  event.pages().clear();
  event.setId(id);
  event.setName(name(row));
  event.setX(integer(row, "x", -1));
  event.setY(integer(row, "y", -1));
  const auto& pages = field(row, "pages");
  if (!pages.is_array() || namesOnly) {
    return;
  }

  for (const auto& source : pages) {
    auto& page = event.pages().emplace_back();
    const auto& condition = field(source, "conditions");
    auto& target = page.conditions();
    target.setActorValid(field(condition, "actorValid") == true);
    target.setActorId(integer(condition, "actorId"));
    target.setItemValid(field(condition, "itemValid") == true);
    target.setItemId(integer(condition, "itemId"));
    target.setSwitch1Valid(field(condition, "switch1Valid") == true);
    target.setSwitch1Id(integer(condition, "switch1Id"));
    target.setSwitch2Valid(field(condition, "switch2Valid") == true);
    target.setSwitch2Id(integer(condition, "switch2Id"));
    target.setVariableValid(field(condition, "variableValid") == true);
    target.setVariableId(integer(condition, "variableId"));
    CommandRows::parseList(field(source, "list"), page.list());
  }
}

void ReferenceSearchData::indexTroop(Troops& troops, std::size_t slot, const Json& row) {
  const int id = rpgm::catalogueId(row, slot);
  if (id <= 0) {
    return;
  }

  const EditStamp::Loading loading;
  auto& troop = troops.troops().emplace_back();
  troop.setValid(true);
  troop.setId(id);
  troop.setName(name(row));
  const auto& members = field(row, "members");
  if (members.is_array()) {
    for (const auto& member : members) {
      troop.members().emplace_back().setEnemyId(integer(member, "enemyId"));
    }
  }

  const auto& pages = field(row, "pages");
  if (!pages.is_array()) {
    return;
  }

  for (const auto& source : pages) {
    auto& page = troop.pages().emplace_back();
    const auto& condition = field(source, "conditions");
    auto& target = page.conditions();
    target.setActorValid(field(condition, "actorValid") == true);
    target.setActorId(integer(condition, "actorId"));
    target.setSwitchValid(field(condition, "switchValid") == true);
    target.setSwitchId(integer(condition, "switchId"));
    CommandRows::parseList(field(source, "list"), page.list());
  }
}

void ReferenceSearchData::indexCommon(CommonEvents& common, std::size_t slot, const nlohmann::ordered_json& row, bool namesOnly) {
  if (slot == 0 || slot >= common.events().size()) {
    return;
  }

  auto& item = common.events().at(slot);
  const int id = rpgm::catalogueId(row, slot);
  if (id <= 0) {
    item.reset();
    return;
  }

  const EditStamp::Loading loading;
  auto& event = item.emplace();
  event.setId(id);
  event.setName(name(row));
  event.setSwitchId(integer(row, "switchId"));
  if (const auto trigger = magic_enum::enum_cast<CommonEventTriggerType>(integer(row, "trigger"))) {
    event.setTrigger(*trigger);
  }

  if (!namesOnly) {
    CommandRows::parseList(field(row, "list"), event.commands());
  }
}

bool rpgm::references::hasEntry(const nlohmann::ordered_json& rows, std::string_view file, int id, int entry, int learningSkill) {
  if (id <= 0 || !rows.is_array() || std::cmp_greater_equal(id, rows.size())) {
    return false;
  }

  const auto slot = static_cast<std::size_t>(id);
  const auto& row = rows.at(slot);
  if (catalogueId(row, slot) != id) {
    return false;
  }

  if (learningSkill > 0) {
    const ClassLearnings skills(row);
    return file == files::CLASSES && entry >= 0 && std::cmp_less(entry, skills.size()) && skills.at(static_cast<std::size_t>(entry)).skillId() == learningSkill;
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
  if (catalogue == nullptr || id <= 0) {
    return;
  }

  const bool effects = catalogue->effects();
  const auto entries = row.find(catalogue->field());
  const bool populated = entries != row.end() && entries->is_array() && !entries->empty();
  const auto skills = row.find("learnings");
  const bool learns = parent == SpecialDataParent::Classes && skills != row.end() && skills->is_array() && !skills->empty();
  if (!populated && !learns) {
    records.erase(id);
    return;
  }

  const EditStamp::Loading loading;
  // Skipped slots in a sparse replacement must not inherit the old references.
  Record record;
  record.name = name(row);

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

  if (populated) {
    if (effects) {
      read(record.effects);
    } else {
      read(record.traits);
    }
  }

  if (learns) {
    record.learnings.reserve(skills->size());
    for (const auto& skill : *skills) {
      record.learnings.push_back({.skillId = rpgm::ClassLearnings::number(skill, "skillId"), .level = rpgm::ClassLearnings::number(skill, "level")});
    }
  }

  records.insert_or_assign(id, std::move(record));
}

SearchResult SearchResult::learning(int classId, int slot, int skillId) {
  SearchResult result(SpecialDataParent::Classes, classId, slot);
  result.m_learningSkill = skillId;
  return result;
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

SearchResult SearchResult::mapProperty(int mapId, std::optional<int> encounter) {
  SearchResult result;
  result.m_resultSource = ResultSource::MapProperty;
  result.m_mapId = mapId;
  result.m_step = encounter.value_or(-1);
  return result;
}

bool SearchResult::matchesMapProperty(int id, SearchType type) const {
  if (!isCurrent() || m_resultSource != ResultSource::MapProperty || id <= 0) {
    return false;
  }

  const auto matches = [&](const ReferenceSearchData::MapLinks& links) {
    if (m_step < 0) {
      return type == SearchType::Tileset && links.tileset == id;
    }

    const auto row = static_cast<std::size_t>(m_step);
    return type == SearchType::Troop && row < links.troops.size() && links.troops.at(row) == id;
  };

  if (m_data && m_data->maps.contains(m_mapId)) {
    return matches(m_data->maps.at(m_mapId).links);
  }

  const auto* info = loadedSearchMap(m_mapId);
  return info != nullptr && matches(ReferenceSearchData::MapLinks::read(*info->map()));
}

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

SearchResult SearchResult::troopMember(int troopId, int index) {
  SearchResult result;
  result.m_resultSource = ResultSource::TroopMember;
  result.m_parentId = troopId;
  result.m_dataId = index;
  return result;
}

SearchResult SearchResult::troopPage(int troopId, int page, const std::shared_ptr<IEventCommand>& command, int step) {
  SearchResult result;
  result.m_resultSource = ResultSource::TroopPage;
  result.m_parentId = troopId;
  result.m_page = page;
  result.m_command = command;
  result.m_step = step;
  return result;
}

const Troop* SearchResult::getTroop() const {
  if (!isCurrent() || (m_resultSource != ResultSource::TroopMember && m_resultSource != ResultSource::TroopPage)) {
    return nullptr;
  }

  if (m_data && m_data->troops) {
    return m_data->troops->troop(m_parentId);
  }

  const auto& troops = Database::instance()->troops;
  return troops ? troops->troop(m_parentId) : nullptr;
}

std::optional<int> SearchResult::troopSlot(const Json& rows) const {
  if (m_parentId <= 0 || !rows.is_array()) {
    return std::nullopt;
  }

  // Imported records can have an ID different from the physical slot.
  std::size_t slot = 1;
  while (slot < rows.size() && rpgm::catalogueId(rows.at(slot), slot) != m_parentId) {
    ++slot;
  }

  if (slot >= rows.size() || !std::in_range<int>(slot)) {
    return std::nullopt;
  }

  const auto index = static_cast<int>(slot);
  const auto& row = rows.at(slot);
  if (m_resultSource == ResultSource::TroopMember) {
    const auto& members = field(row, "members");
    const bool valid = members.is_array() && m_dataId >= 0 && std::cmp_less(m_dataId, members.size()) && members.at(m_dataId).is_object();
    return valid ? std::optional{index} : std::nullopt;
  }

  const auto& pages = field(row, "pages");
  if (m_resultSource != ResultSource::TroopPage || !pages.is_array() || m_page < 0 || std::cmp_greater_equal(m_page, pages.size()) || !pages.at(m_page).is_object()) {
    return std::nullopt;
  }

  const auto& page = pages.at(m_page);
  if (m_step < 0) {
    return field(page, "conditions").is_object() ? std::optional{index} : std::nullopt;
  }

  const auto& list = field(page, "list");
  const bool valid = list.is_array() && std::cmp_less(m_step, list.size()) && list.at(m_step).is_object();
  return valid ? std::optional{index} : std::nullopt;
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
  case ResultSource::MapProperty:
  case ResultSource::Event:
    if (const auto map = m_data->maps.find(m_mapId); map != m_data->maps.end()) {
      source->maps.insert(*map);
    }

    break;
  case ResultSource::TroopMember:
  case ResultSource::TroopPage:
    source->troops = m_data->troops;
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

  const auto learningAt = [&](const std::string& name, const auto& entries) -> std::optional<Property> {
    const auto slot = static_cast<std::size_t>(m_dataId);
    if (type != SearchType::Skill || target != m_learningSkill || slot >= entries.size()) {
      return {};
    }

    const auto& entry = entries.at(slot);
    ReferenceSearchData::Learning skill;
    if constexpr (requires { entry.skillId(); }) {
      skill = {.skillId = entry.skillId(), .level = entry.level()};
    } else {
      skill = entry;
    }

    if (skill.skillId != target) {
      return {};
    }

    return Property{.name = name, .code = skill};
  };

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
    if (m_learningSkill > 0) {
      return learningAt(record.name, record.learnings);
    }

    return catalogue->effects() ? read(record.name, record.effects) : read(record.name, record.traits);
  }

  const auto lookup = [&](auto& rows) -> std::optional<Property> {
    const auto found = std::ranges::find_if(rows, [&](const auto& record) {
      return record.id() == m_parentId;
    });
    if (found == rows.end()) {
      return {};
    }

    if constexpr (requires { found->learnings(); }) {
      if (m_learningSkill > 0) {
        return learningAt(found->name(), found->learnings());
      }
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
