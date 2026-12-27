#ifndef ORE_MAP_MAPASSEMBLY_HPP
#define ORE_MAP_MAPASSEMBLY_HPP

#include "Editor/Map/MapPlacement.hpp"

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <unordered_map>
#include <vector>

namespace editor {
class MapTreeDocument;

class MapAssembly {
public:
  using Json = nlohmann::ordered_json;

  struct Source {
    int mapId{}, x{}, y{};
    std::unordered_map<int, int> eventIds;
    // Only reassigned regions appear here. ID zero always stays unassigned.
    std::unordered_map<int, int> regionIds;
    // compose assigns consecutive event IDs starting at 1. Zero denotes a sparse translation.
    int denseEventCount{};
  };

  // On failure only error is changed. Successful source offsets are relative
  // to the upper-left tile of the finished map.
  [[nodiscard]] static bool compose(MapTreeDocument& document, const std::vector<MapPlacement>& placements, int destinationMapId, Json& result, std::string& error, std::vector<std::string>& warnings,
                                    std::vector<Source>* sources = nullptr);

  // Event ID and position are already translated. Command references may
  // point forward to any map, including events later in the same source.
  static void remapEvent(Json& event, const MapPlacement& source, int destinationId, const std::vector<Source>& transformedPlacements, std::vector<std::string>& warnings);
};
} // namespace editor

#endif
