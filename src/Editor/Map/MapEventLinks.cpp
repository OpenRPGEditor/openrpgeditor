#include "Editor/Map/MapAssembly.hpp"

#include "Database/CommandValidation.hpp"
#include "Database/EditStamp.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/SetEventLocation.hpp"
#include "Database/EventCommands/SetMovementRoute.hpp"
#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/EventCommands/ShowAnimation.hpp"
#include "Database/EventCommands/ShowBalloonIcon.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Database/Globals.hpp"
#include "Database/ReferenceSearch.hpp"
#include "Editor/Map/MapPlacement.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Json = MapAssembly::Json;
using Source = MapAssembly::Source;
using glacier::trFormat;

std::optional<int> integer(const Json& value) {
  if (value.is_number_unsigned()) {
    const auto number = value.get<std::uint64_t>();

    if (std::in_range<int>(number)) {
      return static_cast<int>(number);
    }
  } else if (value.is_number_integer()) {
    const auto number = value.get<std::int64_t>();

    if (std::in_range<int>(number)) {
      return static_cast<int>(number);
    }
  }

  return {};
}

std::optional<int> field(const Json& row, const char* key) {
  const auto value = row.find(key);
  return value == row.end() ? std::nullopt : integer(*value);
}

EventCode code(const Json& row) {
  return static_cast<EventCode>(field(row, "code").value_or(0));
}

// Typed command constructors require a complete operand prefix. Only patch
// fields we translate, preserving extension arguments, custom keys and holes.
bool integerPrefix(const Json& params, std::size_t count) {
  return params.is_array() && params.size() >= count && std::all_of(params.begin(), params.begin() + static_cast<std::ptrdiff_t>(count), [](const Json& value) {
           return integer(value).has_value();
         });
}

bool hasScript(const Json& route) {
  const auto steps = route.find("list");
  return steps != route.end() && steps->is_array() && std::ranges::any_of(*steps, [](const Json& step) {
           return code(step) == EventCode::Script_del_Movement;
         });
}

struct PageLinks {
  const Source& local;
  int destination{};
  std::span<const Source> sources;
  const MapAssembly::Locate* locate{};
  bool custom{}, dynamic{}, unresolved{}, indirect{};

  bool shift(int& column, int& row, const Source& target) {
    if (locate != nullptr) {
      const auto tile = (*locate)(column, row);
      if (!tile || tile->mapId != destination) {
        unresolved = true;
        return false;
      }

      column = tile->x;
      row = tile->y;
      return true;
    }

    const auto shiftedX = static_cast<std::int64_t>(column) + target.x;
    const auto shiftedY = static_cast<std::int64_t>(row) + target.y;
    if (column < 0 || row < 0 || !std::in_range<int>(shiftedX) || !std::in_range<int>(shiftedY)) {
      unresolved = true;
      return false;
    }

    column = static_cast<int>(shiftedX);
    row = static_cast<int>(shiftedY);
    return true;
  }

  template <typename Command>
  void transfer(Command& command, Json& params, std::size_t mapSlot) {
    if (command.mode == TransferMode::Variable_Designation) {
      dynamic = true;
      return;
    }

    if (command.mode != TransferMode::Direct || command.mapId <= 0) {
      return;
    }

    if (locate != nullptr) {
      if (command.mapId == local.mapId) {
        if (const auto tile = (*locate)(command.x, command.y)) {
          params.at(mapSlot) = tile->mapId;
          params.at(mapSlot + 1) = tile->x;
          params.at(mapSlot + 2) = tile->y;
        } else {
          // A gap still exists on the original map.
          unresolved = true;
        }
      }

      return;
    }

    const auto target = std::ranges::find(sources, command.mapId, &Source::mapId);
    if (target == sources.end() || !shift(command.x, command.y, *target)) {
      return;
    }

    command.remapReferences(SearchType::Map, {{target->mapId, destination}});
    params.at(mapSlot) = command.mapId;
    params.at(mapSlot + 1) = command.x;
    params.at(mapSlot + 2) = command.y;
  }

  int characterTarget(int original, int mapped) {
    if (original > 0 && !local.eventIds.contains(original)) {
      unresolved = true;
      return missingEventId(original);
    }

    return mapped;
  }

  void character(IEventCommand& command, int& id, Json& slot) {
    const int original = id;
    command.remapReferences(SearchType::Event, local.eventIds);
    slot = characterTarget(original, id);
  }

  void placeEvent(Json& params) {
    SetEventLocationCommand command(std::nullopt, params);

    switch (command.mode) {
    case TransferMode::Direct:
      // A failed shift leaves the coordinates unchanged. The engine still
      // moves and turns the target, so its event ID must follow the merge.
      shift(command.x, command.y, local);
      break;
    case TransferMode::Variable_Designation:
      dynamic = true;
      break;
    case TransferMode::Exchange_With_Another_Event:
      break;
    default:
      return;
    }

    // An exchange has two event operands. Visit both in a single pass so
    // swapped or consecutive IDs are each translated exactly once.
    const int target = command.event;
    const int other = command.x;
    command.remapReferences(SearchType::Event, local.eventIds);
    params.at(0) = characterTarget(target, command.event);
    params.at(2) = command.mode == TransferMode::Exchange_With_Another_Event ? characterTarget(other, command.x) : command.x;
    params.at(3) = command.y;
  }

  // A missing event must remain absent even if another placement claims its ID.
  [[nodiscard]] int missingEventId(int id) const {
    if (locate != nullptr) {
      return id;
    }

    if (local.denseEventCount > 0) {
      return id <= local.denseEventCount && local.denseEventCount < std::numeric_limits<int>::max() ? local.denseEventCount + 1 : id;
    }

    int highest{};
    bool assigned{};
    for (const auto& source : sources) {
      for (const auto& entry : source.eventIds) {
        highest = std::max(highest, entry.second);
        assigned |= entry.second == id;
      }
    }

    return assigned && highest < std::numeric_limits<int>::max() ? highest + 1 : id;
  }

  // A partial rename such as 1 -> 8 -> 9 frees 1. A comparison with the
  // previously absent 9 must now compare with 1 to preserve its truth value.
  static int unusedId(int id, const std::unordered_map<int, int>& ids) {
    int candidate = id;
    for (std::size_t step = 0; step < ids.size(); ++step) {
      const auto prior = std::ranges::find_if(ids, [candidate](const auto& entry) {
        return entry.second == candidate;
      });
      if (prior == ids.end()) {
        break;
      }

      candidate = prior->first;
    }

    return candidate;
  }

  // An ID returned in a variable is safe to follow only into an adjacent
  // constant equality test. A label, write, wait or branch ends that proof.
  bool compare(const Json& query, Json* next, int variable, const std::unordered_map<int, int>& ids, bool eventId = false) {
    const auto indent = field(query, "indent");
    if (next == nullptr || variable <= 0 || !indent || *indent < 0 || code(*next) != EventCode::Conditional_Branch || field(*next, "indent") != indent) {
      return false;
    }

    const auto params = next->find("parameters");
    if (params == next->end() || !integerPrefix(*params, 5) || params->at(0) != magic_enum::enum_integer(ConditionType::Variable)) {
      return false;
    }

    const ConditionalBranchCommand branch(std::nullopt, *params);
    const auto compared = ReferenceSearch::comparedConstant(branch, variable);
    if (!compared) {
      return false;
    }

    const int constant = *compared;
    if (constant <= 0) {
      return true;
    }

    const auto replacement = ids.find(constant);
    if (replacement != ids.end()) {
      if (replacement->second > 0) {
        params->at(3) = replacement->second;
      }

      return true;
    }

    if (eventId) {
      unresolved = true;
      params->at(3) = missingEventId(constant);
    } else {
      params->at(3) = unusedId(constant, ids);
    }

    return true;
  }

  void location(const Json& row, Json& params, Json* next) {
    GetLocationInfoCommand command(std::nullopt, params);
    if (command.type < TileType::Terrain_Tag || command.type > TileType::Region_ID) {
      return;
    }

    switch (command.source) {
    case LocationSource::Direct_designation:
      if (!shift(command.x, command.y, local)) {
        return;
      }

      params.at(3) = command.x;
      params.at(4) = command.y;
      break;
    case LocationSource::Designation_with_variables:
      dynamic = true;
      return;
    case LocationSource::Character:
      character(command, command.x, params.at(3));
      break;
    default:
      return;
    }

    // A moving character can cross source boundaries in the assembled map.
    // Only a literal tile identifies the source of the returned ID.
    if (command.type == TileType::Event_ID || (command.type == TileType::Region_ID && !local.regionIds.empty())) {
      const auto& ids = command.type == TileType::Event_ID ? local.eventIds : local.regionIds;
      indirect |= command.source != LocationSource::Direct_designation || !compare(row, next, command.variable, ids, command.type == TileType::Event_ID);
    }
  }

  void variables(const Json& row, Json& params, Json* next) {
    if (!integerPrefix(params, 4)) {
      return;
    }

    if (params.at(3) == magic_enum::enum_integer(VariableControlOperand::Script)) {
      custom = true;
      return;
    }

    if (params.at(3) != magic_enum::enum_integer(VariableControlOperand::Game_Data) || !integerPrefix(params, 7)) {
      return;
    }

    ControlVariables command(std::nullopt, params);
    if (command.gameData.type == GameDataType::Character) {
      character(command, command.gameData.value, params.at(5));
      dynamic |= (command.gameData.rawSource == magic_enum::enum_integer(CharacterDataSource::Map_X) && local.x != 0) ||
                 (command.gameData.rawSource == magic_enum::enum_integer(CharacterDataSource::Map_Y) && local.y != 0);
    } else if (command.gameData.type == GameDataType::Other && command.gameData.value == magic_enum::enum_integer(OtherDataSource::Map_ID)) {
      indirect |= command.operation != VariableControlOperation::_set__del_Set || command.start != command.end || !compare(row, next, command.start, {{local.mapId, destination}});
    }
  }

  void remap(Json& row, Json* next) {
    const auto kind = code(row);
    if (kind == EventCode::Script || kind == EventCode::Next_Script || kind == EventCode::Plugin_Command_del_MV || kind == EventCode::Plugin_Command_del_MZ ||
        kind == EventCode::Next_PluginMZ_Command) {
      custom = true;
      return;
    }

    const auto values = row.find("parameters");
    if (values == row.end() || !values->is_array()) {
      return;
    }

    auto& params = *values;

    switch (kind) {
    case EventCode::Transfer_Player:
      if (integerPrefix(params, 6)) {
        TransferPlayerCommand command(std::nullopt, params);
        transfer(command, params, 1);
      }

      break;
    case EventCode::Set_Vehicle_Location:
      if (integerPrefix(params, 5)) {
        SetVehicleLocationCommand command(std::nullopt, params);
        transfer(command, params, 2);
      }

      break;
    case EventCode::Set_Event_Location:
      if (integerPrefix(params, 5)) {
        placeEvent(params);
      }

      break;
    case EventCode::Get_Location_Info:
      if (validCommandParameters(magic_enum::enum_integer(kind), params)) {
        location(row, params, next);
      }

      break;
    case EventCode::Conditional_Branch:
      if (integerPrefix(params, 1) && params.at(0) == magic_enum::enum_integer(ConditionType::Script)) {
        custom = true;
      } else if (integerPrefix(params, 3) && params.at(0) == magic_enum::enum_integer(ConditionType::Character)) {
        ConditionalBranchCommand command(std::nullopt, params);
        character(command, command.character.id, params.at(1));
      }

      break;
    case EventCode::Control_Variables:
      variables(row, params, next);
      break;
    case EventCode::Set_Movement_Route:
      if (params.size() >= 2 && params.at(1).contains("list") && params.at(1).at("list").is_array()) {
        custom |= hasScript(params.at(1));
        if (integerPrefix(params, 1)) {
          // Leave the opaque route and its separate 505 rows intact.
          SetMovementRouteCommand command;
          command.character = params.at(0).get<int>();
          character(command, command.character, params.at(0));
        }
      }

      break;
    case EventCode::Movement_Route_Step:
      custom |= !params.empty() && code(params.at(0)) == EventCode::Script_del_Movement;
      break;
    case EventCode::Show_Animation:
      if (integerPrefix(params, 2) && params.size() >= 3 && params.at(2).is_boolean()) {
        ShowAnimationCommand command(std::nullopt, params);
        character(command, command.character, params.at(0));
      }

      break;
    case EventCode::Show_Balloon_Icon:
      if (integerPrefix(params, 2) && params.size() >= 3 && params.at(2).is_boolean()) {
        ShowBalloonIconCommand command(std::nullopt, params);
        character(command, command.id, params.at(0));
      }

      break;
    default:
      break;
    }
  }
};
} // namespace

void MapAssembly::remapEvent(Json& event, const MapPlacement& source, int destinationId, const std::vector<Source>& transformedPlacements, std::vector<std::string>& warnings, const Locate& locate) {
  const auto local = std::ranges::find(transformedPlacements, source.mapId, &Source::mapId);
  const auto pages = event.find("pages");
  if (pages == event.end() || !pages->is_array() || destinationId <= 0 || local == transformedPlacements.end()) {
    return;
  }

  const EditStamp::Loading loading;
  const int id = field(event, "id").value_or(0);

  for (std::size_t pageIndex = 0; pageIndex < pages->size(); ++pageIndex) {
    auto& page = pages->at(pageIndex);
    PageLinks links{.local = *local, .destination = destinationId, .sources = transformedPlacements, .locate = locate ? &locate : nullptr};
    if (const auto route = page.find("moveRoute"); route != page.end()) {
      links.custom = hasScript(*route);
    }

    if (const auto list = page.find("list"); list != page.end() && list->is_array()) {
      for (std::size_t step = 0; step < list->size(); ++step) {
        links.remap(list->at(step), step + 1 < list->size() ? &list->at(step + 1) : nullptr);
      }
    }

    if (links.custom) {
      warnings.push_back(trFormat("Event {}, page {} from map {} contains scripts or plugin commands. Check their map, event and region references.", id, pageIndex + 1, source.mapId));
    }

    if (links.dynamic) {
      warnings.push_back(trFormat("Event {}, page {} from map {} uses variables for a location. Check the map ID and coordinates.", id, pageIndex + 1, source.mapId));
    }

    if (links.unresolved) {
      warnings.push_back(trFormat("Event {}, page {} from map {} has a missing event or invalid location. Check its destination.", id, pageIndex + 1, source.mapId));
    }

    if (links.indirect) {
      warnings.push_back(trFormat("Event {}, page {} from map {} stores an ID in a variable. Check later uses of that variable.", id, pageIndex + 1, source.mapId));
    }
  }
}
} // namespace editor
