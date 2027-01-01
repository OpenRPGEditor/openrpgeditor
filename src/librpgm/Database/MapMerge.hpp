#pragma once

#include "Database/MapEventLinks.hpp"
#include "Database/MapPlacement.hpp"
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <vector>

namespace rpgm {
class MapMerge {
public:
  using Json = nlohmann::ordered_json;

  struct Region {
    std::string name;
    std::optional<std::uint32_t> color;
  };

  using Regions = std::map<int, Region>;
  using MapRegions = std::map<int, Regions>;

  enum class RegionReason : std::uint8_t {
    UnassignedConflict,
    Exhausted,
    Reassigned,
    GapEncounters,
  };

  struct RegionIssue {
    RegionReason reason{};
    int mapId{}, original{}, destination{};
  };

  using Origins = std::map<int, std::shared_ptr<const MapSplitLinks>>;
  using Lookup = std::function<const Json*(int)>;

  enum class Error : std::uint8_t {
    None,
    TooFewMaps,
    InvalidDestination,
    DuplicateMap,
    InvalidSource,
    DifferentTilesets,
    OutsideBounds,
    Overlap,
    InvalidSlot,
    EventLimit,
    InvalidEncounters,
    InvalidResult,
  };

  struct EventIssue {
    int mapId{};
    MapEventLinks::Issue issue;
  };

  struct Result {
    Error error{};
    int mapId{}, otherId{};
    Json map;
    std::vector<MapEventLinks::Source> sources;
    bool settingsDiffer{};
    std::vector<RegionIssue> regionIssues;
    std::vector<EventIssue> eventIssues;
  };

  // Resolve maps lazily in placement order. The caller owns each returned
  // record and keeps it valid until composition finishes.
  [[nodiscard]] static Result compose(const std::vector<MapPlacement>& placements, int destinationMapId, const Lookup& lookup, int eventLimit = 0, const MapRegions& definitions = {},
                                      const Origins& origins = {});
};
} // namespace rpgm
