#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace rpgm {
class MergeEventSlots;
struct MapSplitLinks;

class MapEventLinks {
public:
  struct Source {
    int mapId{}, x{}, y{};
    std::unordered_map<int, int> eventIds;
    // Only reassigned regions appear here. ID zero always stays unassigned.
    std::unordered_map<int, int> regionIds;
    // Only dense assignments use the fast range check for missing references.
    int denseEventCount{};
  };

  struct Tile {
    int mapId{};
    int x{};
    int y{};
  };

  struct Rejoin {
    const MapSplitLinks* origin{};
    std::unordered_map<int, int> eventIds;
    std::unordered_map<int, std::size_t> pieces;
  };

  using Locate = std::function<std::optional<Tile>(int, int)>;

  enum class Reason : std::uint8_t {
    CustomCommand,
    VariableLocation,
    MissingTarget,
    IndirectId,
  };

  struct Issue {
    int eventId;
    std::size_t page;
    Reason reason;
    // One-based source rows. Autonomous movement has its own step numbering.
    std::vector<std::size_t> steps;
    std::vector<std::size_t> autonomousSteps;
  };

  // Resolve forward references once every destination slot is known.
  [[nodiscard]] static std::vector<Issue> remap(nlohmann::ordered_json& event, int sourceId, int destinationId, std::span<const Source> sources, const Locate& locate = {},
                                                const MergeEventSlots* slots = nullptr);
  [[nodiscard]] static std::vector<Issue> remap(nlohmann::ordered_json& event, int sourceId, int destinationId, std::span<const Source> sources, const Locate& locate, const MergeEventSlots* slots,
                                                MapSplitLinks* split, const Rejoin* rejoin);
};

// Only pieces sharing this snapshot may resolve one another's event slots.
struct MapSplitLinks {
  using Command = std::tuple<int, std::size_t, std::size_t>;
  std::map<Command, MapEventLinks::Tile> destinations;
};
} // namespace rpgm
