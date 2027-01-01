#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace rpgm {
class MergeEventSlots;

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
};
} // namespace rpgm
