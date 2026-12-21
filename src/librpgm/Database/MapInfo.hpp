#pragma once

#include "Database/Map.hpp"
#include "nlohmann/json.hpp"
#include <string>

class ISerializable;

class MapInfo final : public IModifiable {
  friend class MapInfosSerializer;
  friend void to_json(nlohmann::ordered_json& json, const MapInfo& mapinfo);
  friend void from_json(const nlohmann::ordered_json& json, MapInfo& mapinfo);
  friend class MapInfos; // TODO: Remove this

public:
  MapInfo() = default;

  MapInfo(const MapInfo& other)
  : IModifiable(other)
  , m_expanded(other.m_expanded)
  , m_id(other.m_id)
  , m_name(other.m_name)
  , m_order(other.m_order)
  , m_parentId(other.m_parentId)
  , m_scrollX(other.m_scrollX)
  , m_scrollY(other.m_scrollY)
  , m_children(other.m_children) {
    if (other.m_map) {
      m_map = std::make_unique<Map>(other.m_map->clone());
    }
  };

  MapInfo& operator=(const MapInfo& other) {
    IModifiable::operator=(other);
    m_expanded = other.m_expanded;
    m_id = other.m_id;
    m_name = other.m_name;
    m_order = other.m_order;
    m_parentId = other.m_parentId;
    m_scrollX = other.m_scrollX;
    m_scrollY = other.m_scrollY;
    m_pending.reset();
    m_children = other.m_children;
    m_map = other.m_map ? std::make_unique<Map>(other.m_map->clone()) : nullptr;
    return *this;
  }

  MapInfo(MapInfo&& other) noexcept
  : IModifiable(other)
  , m_expanded(other.m_expanded)
  , m_id(other.m_id)
  , m_name(std::move(other.m_name))
  , m_order(other.m_order)
  , m_parentId(other.m_parentId)
  , m_scrollX(other.m_scrollX)
  , m_scrollY(other.m_scrollY)
  , m_children(std::move(other.m_children)) {
    takeMap(std::move(other));
  }

  MapInfo& operator=(MapInfo&& other) noexcept {
    IModifiable::operator=(std::move(other));
    m_expanded = other.m_expanded;
    m_id = other.m_id;
    m_name = std::move(other.m_name);
    m_order = other.m_order;
    m_parentId = other.m_parentId;
    m_scrollX = other.m_scrollX;
    m_scrollY = other.m_scrollY;
    m_children = std::move(other.m_children);
    takeMap(std::move(other));
    return *this;
  }

  [[nodiscard]] int id() const {
    return m_id;
  }

  void setId(const int id);

  [[nodiscard]] bool expanded() const {
    return m_expanded;
  }

  void setExpanded(const bool expanded) {
    m_expanded = expanded;
  }

  [[nodiscard]] const std::string& name() const {
    return m_name;
  }

  void setName(const std::string& name);

  [[nodiscard]] int order() const {
    return m_order;
  }

  void setOrder(const int order) {
    m_order = order;
  }

  [[nodiscard]] int parentId() const {
    return m_parentId;
  }

  void setParentId(const int parentId) {
    m_parentId = parentId;
  }

  [[nodiscard]] double scrollX() const {
    return m_scrollX;
  }

  void setScrollX(const double scrollX) {
    m_scrollX = scrollX;
  }

  [[nodiscard]] double scrollY() const {
    return m_scrollY;
  }

  void setScrollY(const double scrollY) {
    m_scrollY = scrollY;
  }

  std::vector<MapInfo*>& children() {
    return m_children;
  }

  [[nodiscard]] const std::vector<MapInfo*>& children() const {
    return m_children;
  }

  Map* map(bool loadSync = false);
  [[nodiscard]] const Map* map(bool loadSync = false) const;

  bool mapLoaded() const {
    return m_map != nullptr;
  }

  Event* event(const int id) {
    return m_map ? m_map->event(id) : nullptr;
  }

  [[nodiscard]] const Event* event(const int id) const {
    return m_map ? m_map->event(id) : nullptr;
  }

  MapInfo clone() const {
    return MapInfo(*this, 1);
  }

  /**
   * Whether the map is loaded and has unsaved changes. The map isn't one of the map info's children, it's saved to
   * its own file, separately from MapInfos.json.
   */
  [[nodiscard]] bool isMapModified() const {
    return m_map && m_map->isModified();
  }

  rpgmutils::signal<void(MapInfo*, Map*)>& mapInfoModified();

  void createMap(int width, int height);

private:
  MapInfo(const MapInfo& other, int)
  : IModifiable(other)
  , m_expanded(other.m_expanded)
  , m_id(other.m_id)
  , m_name(other.m_name)
  , m_order(other.m_order)
  , m_parentId(other.m_parentId)
  , m_scrollX(other.m_scrollX)
  , m_scrollY(other.m_scrollY) {};
  friend void recursiveSort(MapInfo& in);
  friend class MapInfos;
  friend class MapInfosSerializer;

  bool m_expanded{};
  int m_id{};
  std::string m_name;
  int m_order{};
  int m_parentId{};
  double m_scrollX{};
  double m_scrollY{};

  std::vector<MapInfo*> m_children;
  std::unique_ptr<Map> m_map;

  // A pending read follows its record through vector growth. Replacing or
  // deleting the record expires the weak handle held by the completion.
  struct PendingRead {
    MapInfo* target;
  };

  std::shared_ptr<PendingRead> m_pending;

  void takeMap(MapInfo&& other) noexcept {
    m_map = std::move(other.m_map);
    m_pending = std::move(other.m_pending);
    if (m_pending) {
      m_pending->target = this;
    }
  }

  std::optional<rpgmutils::signal<void(MapInfo*, Map*)>> m_mapInfoModified;
};

void to_json(nlohmann::ordered_json& json, const MapInfo& mapinfo);
void from_json(const nlohmann::ordered_json& json, MapInfo& mapinfo);