#include "Database/MapInfo.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/Serializable/FileQueue.hpp"
#include "Database/Serializable/MapSerializer.hpp"

Map* MapInfo::map(const bool loadSync) {
  if (m_map || id() <= 0) {
    return m_map.get();
  }

  auto& queue = FileQueue::instance();
  const auto path = rpgm::files::projectRelative(rpgm::files::mapName(id()));
  if (queue.hasTask(path)) {
    if (!loadSync) {
      return nullptr;
    }

    queue.wait();
    if (m_map) {
      return m_map.get();
    }
  }

  m_pending = std::make_shared<PendingRead>(this);
  queue.enqueue(
      std::make_shared<MapSerializer>(path, id()),
      [pending = std::weak_ptr(m_pending)](const auto& result) {
        const auto request = pending.lock();
        if (!request) {
          return;
        }

        auto& info = *request->target;
        const auto source = std::static_pointer_cast<MapSerializer>(result);
        if (source->mapId() != info.id() || info.m_map || !source->data().isValid()) {
          return;
        }

        info.m_map = std::make_unique<Map>(source->data().clone());
        info.m_map->markSaved();
        info.m_pending.reset();
        RPGM_INFO("Map{:03} loaded", info.id());
      },
      loadSync);
  return m_map.get();
}

void MapInfo::setId(const int id) {
  m_id = id;
  emit_signal(mapInfoModified(), this, m_map.get());
}

void MapInfo::setName(const std::string& name) {
  m_name = name;
  emit_signal(mapInfoModified(), this, m_map.get());
}

[[nodiscard]] const Map* MapInfo::map(const bool loadSync) const {
  return const_cast<MapInfo*>(this)->map(loadSync);
}

void MapInfo::createMap(const int width, const int height) {
  m_map = std::make_unique<Map>(width, height);
}

rpgmutils::signal<void(MapInfo*, Map*)>& MapInfo::mapInfoModified() {
  if (!m_mapInfoModified) {
    m_mapInfoModified.emplace();
  }

  return *m_mapInfoModified;
}

void to_json(nlohmann::ordered_json& json, const MapInfo& mapinfo) {
  json = {
      {"id", mapinfo.m_id},           {"expanded", mapinfo.m_expanded}, {"name", mapinfo.m_name}, {"order", mapinfo.m_order}, {"parentId", mapinfo.m_parentId},
      {"scrollX", mapinfo.m_scrollX}, {"scrollY", mapinfo.m_scrollY},
  };
}

void from_json(const nlohmann::ordered_json& json, MapInfo& mapinfo) {
  mapinfo.m_id = json.value("id", mapinfo.m_id);
  mapinfo.m_expanded = json.value("expanded", mapinfo.m_expanded);
  mapinfo.m_name = json.value("name", mapinfo.m_name);
  mapinfo.m_order = json.value("order", mapinfo.m_order);
  mapinfo.m_parentId = json.value("parentId", mapinfo.m_parentId);
  mapinfo.m_scrollX = json.value("scrollX", mapinfo.m_scrollX);
  mapinfo.m_scrollY = json.value("scrollY", mapinfo.m_scrollY);
}
