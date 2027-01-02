#pragma once
#include "Database/Globals.hpp"
#include <cstddef>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <vector>

namespace rpgm {
struct MapSplitLinks;
}

namespace editor {
struct Project;
struct MapState;
class RegionDefinitions;

// Map IDs are persistent keys, never tree rows or Project::maps indices.
class MapTreeDocument {
public:
  using Json = nlohmann::ordered_json;
  enum class Drop {
    Into,
    Before,
    After,
  };

  struct Insertion {
    int id{};
    Json info;
    Json map;
    std::shared_ptr<const rpgm::MapSplitLinks> origin;
  };

  MapTreeDocument();
  ~MapTreeDocument();
  bool open(Project& project);
  void reset();
  [[nodiscard]] bool canMove(int id, int target, Drop where) const;
  bool move(int id, int target, Drop where);
  [[nodiscard]] int nextId() const;
  [[nodiscard]] std::vector<int> nextIds(std::size_t count) const;

  // A derived map can already contain links to its proposed ID. Fail instead
  // of assigning a different ID if it was claimed while preparing the map.
  int insert(int parentId, Json info, Json map, int expectedId = 0);
  // Use IDs in nextIds order. Keep the current map selected and undo all siblings together.
  bool insertBatch(int parentId, std::vector<Insertion> items);
  bool erase(int id, MapState* replacement = nullptr);
  bool edit(int id, Json info, Json map);
  bool setState(int id, MapStateType state);
  [[nodiscard]] MapStateType state(int id) const;
  bool setExpanded(int id, bool expanded);
  bool setCurrent(int id);
  [[nodiscard]] const Json* info(int id) const;
  [[nodiscard]] const Json* map(int id);
  [[nodiscard]] std::shared_ptr<const Json> mapSnapshot(int id);
  [[nodiscard]] std::shared_ptr<const rpgm::MapSplitLinks> splitOrigin(int id) const;
  [[nodiscard]] int eventLimit() const;
  bool capture(const MapState& canvas);
  bool load(MapState& target, int id);
  bool reload(const MapState& canvas, MapState& replacement);
  bool prepareRegions(RegionDefinitions& target, int id);
  bool loadRegions(RegionDefinitions& target, int id);
  [[nodiscard]] bool mapModified(int id) const;
  [[nodiscard]] bool canUndo() const;
  [[nodiscard]] bool canRedo() const;
  [[nodiscard]] bool wouldRemove(int id, bool redo) const;
  // Prepare the resulting canvas before committing a history transition.
  bool undo(MapState* replacement = nullptr);
  bool redo(MapState* replacement = nullptr);
  [[nodiscard]] bool isModified() const;
  bool save(MapState* canvas = nullptr, const std::map<int, RegionDefinitions*>& parked = {});
  [[nodiscard]] const std::string& error() const;

private:
  int insertMaps(int parentId, std::span<Insertion> items, bool selectFirst);

  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
