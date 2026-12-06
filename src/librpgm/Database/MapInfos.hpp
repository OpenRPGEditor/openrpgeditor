#pragma once

#include "Database/MapInfo.hpp"

#include <algorithm>

class MapInfos final : public IModifiable {
public:
  MapInfos() { m_mapinfos.emplace_back(); }
  friend class MapInfosSerializer;

  [[nodiscard]] MapInfo* map(int id) {
    for (auto& item : m_mapinfos) {
      if (item && item->id() == id) {
        return &item.value();
      }
    }
    return nullptr;
  }

  [[nodiscard]] const MapInfo* map(int id) const {
    for (const auto& set : m_mapinfos) {
      if (set && set->id() == id) {
        return &set.value();
      }
    }

    return nullptr;
  }

  bool empty() const { return m_mapinfos.empty(); }

  MapInfo& root() { return m_mapinfos[0].value(); }
  const MapInfo& root() const { return m_mapinfos[0].value(); }

  void buildTree(bool reset = false);

  std::vector<std::optional<MapInfo>>& mapInfos() { return m_mapinfos; }
  const std::vector<std::optional<MapInfo>>& mapInfos() const { return m_mapinfos; }

  /**
   * Whether any loaded map has unsaved changes. Maps are saved to their own files, so isModified() doesn't cover them.
   */
  [[nodiscard]] bool hasModifiedMaps() const {
    return std::ranges::any_of(m_mapinfos, [](const auto& info) { return info && info->isMapModified(); });
  }

  void setCurrentMap(MapInfo* map) { m_currentMap = map; }
  MapInfo* currentMap() { return m_currentMap; }
  const MapInfo* currentMap() const { return m_currentMap; }

  void loadAllMaps();

  void rebuildOrdering();

  void closeAllUnmodified() {
    for (auto& info : m_mapinfos) {
      if (!info) {
        continue;
      }
      info->closeIfNotModified();
    }
  }

  void connectSignals();
  
    
  int findFirstAvailableId() const {
    for (int i = 1; i < m_mapinfos.size(); i++) {
      if (m_mapinfos[i] == std::nullopt) {
        return i;
      }
    }
    // If there isn't an unoccupied slot, return the array size
    return m_mapinfos.size();
  }
  
  MapInfo* createMap(int id, const int width, const int height, const int parent);
  bool deleteMap(int id);
  /**
   * Puts @p info, with its map if it has one loaded, back where its id says, for undoing deleting a map or redoing
   * creating one.
   */
  void restoreMap(const MapInfo& info);

protected:
  void forEachChild(const std::function<void(IModifiable&)>& visit) override;

private:
  std::vector<std::optional<MapInfo>> m_mapinfos;
  MapInfo* m_currentMap = nullptr;

  void mapLoadCallback(const std::shared_ptr<ISerializable>& data);
  void onMapInfoModified(MapInfo* mapInfo, Map* map);
};
