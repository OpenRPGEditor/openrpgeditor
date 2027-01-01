#ifndef ORE_MAP_MAPASSEMBLY_HPP
#define ORE_MAP_MAPASSEMBLY_HPP

#include "Database/MapEventLinks.hpp"
#include "Database/MapPlacement.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <vector>

namespace editor {
class MapTreeDocument;

class MapAssembly {
public:
  using Json = nlohmann::ordered_json;

  struct Region {
    std::string name;
    std::optional<std::uint32_t> color;
  };

  using Regions = std::map<int, Region>;
  using MapRegions = std::map<int, Regions>;

  using Source = rpgm::MapEventLinks::Source;

  // On failure only error is changed. Successful source offsets are relative
  // to the upper-left tile of the finished map.
  [[nodiscard]] static bool compose(MapTreeDocument& document, const std::vector<rpgm::MapPlacement>& placements, int destinationMapId, Json& result, std::string& error,
                                    std::vector<std::string>& warnings, std::vector<Source>* sources = nullptr, const MapRegions& definitions = {});

  // Splitting resolves a source tile to a destination map and local tile.
  using Locate = std::function<std::optional<rpgm::MapPlacement>(int, int)>;

  // Event ID and position are already translated. Command references may
  // point forward to any map, including events later in the same source.
  static void remapEvent(Json& event, const rpgm::MapPlacement& source, int destinationId, const std::vector<Source>& transformedPlacements, std::vector<std::string>& warnings,
                         const Locate& locate = {});
};
} // namespace editor

#endif
