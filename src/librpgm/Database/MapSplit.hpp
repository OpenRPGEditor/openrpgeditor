#pragma once

#include "Database/MapEventLinks.hpp"
#include <cstdint>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <vector>

namespace rpgm {
class MapSplit {
public:
  using Json = nlohmann::ordered_json;

  struct Rect {
    int x{}, y{}, width{}, height{};

    bool operator==(const Rect&) const = default;
  };

  enum class Error : std::uint8_t {
    None,
    InvalidSource,
    InvalidDestination,
    OutsideMap,
    Overlap,
    SettingsSize,
    SparseSlots,
    EventLimit,
  };

  // Return a shared snapshot for all sibling pieces, or null if a destination
  // cannot be identified safely after editing the event.
  [[nodiscard]] static std::shared_ptr<const MapSplitLinks> updatedLinks(const Json& before, const Json& after, const std::shared_ptr<const MapSplitLinks>& origin);

  // Preserve sparse event IDs. A zero limit leaves the source IDs unrestricted.
  // Maps and issues are published together only after every piece succeeds.
  [[nodiscard]] static Error compose(const Json& source, int sourceId, const std::vector<Rect>& pieces, const std::vector<int>& ids, std::vector<Json>& maps, std::vector<MapEventLinks::Issue>& issues,
                                     int eventLimit = 0, std::shared_ptr<const rpgm::MapSplitLinks>* origin = nullptr);
};
} // namespace rpgm
