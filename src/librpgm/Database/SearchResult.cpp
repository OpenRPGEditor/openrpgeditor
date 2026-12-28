#include "Database/SearchResult.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

void ReferenceSearchData::indexRecord(Records& records, SpecialDataParent parent, int id, const nlohmann::ordered_json& row) {
  const bool effects = parent == SpecialDataParent::Skills || parent == SpecialDataParent::Items;
  const auto entries = row.find(effects ? "effects" : "traits");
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
