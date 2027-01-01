#include "Database/MapEventLinks.hpp"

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
#include "Database/JsonInteger.hpp"
#include "Database/MergeEventSlots.hpp"
#include "Database/QueryVariablesPriv.hpp"
#include "Database/ReferenceSearch.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace rpgm {
namespace {
using Json = nlohmann::ordered_json;
using Source = MapEventLinks::Source;

std::optional<int> integer(const Json& value) {
  if (!fitsInt(value)) {
    return {};
  }

  return value.get<int>();
}

std::optional<int> field(const Json& row, const char* key) {
  const auto value = row.find(key);
  return value == row.end() ? std::nullopt : integer(*value);
}

EventCode code(const Json& row) {
  return magic_enum::enum_cast<EventCode>(field(row, "code").value_or(0)).value_or(EventCode::Event_Dummy);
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

// Keep only values known on every path. A transfer reads the original
// command stream, so later uses of its variables keep their original values.
class TransferVariables {
public:
  void observe(EventCode kind, const Json& row) {
    const auto indent = field(row, "indent");
    const auto params = row.find("parameters");
    // Unknown opcodes also decode to Event_Dummy. Only an actual terminator
    // can carry known values to the end of a conditional arm.
    const bool unknown = kind == EventCode::Event_Dummy && field(row, "code") != magic_enum::enum_integer(EventCode::Event_Dummy);
    if (unknown || !indent || *indent < 0 || params == row.end() || !params->is_array()) {
      clear();
      return;
    }

    if (kind == EventCode::Else || kind == EventCode::End) {
      if (m_branches.empty() || std::cmp_not_equal(*indent, m_branches.size() - 1)) {
        clear();
        return;
      }

      auto& branch = m_branches.back();
      if (kind == EventCode::Else) {
        if (branch.hasElse) {
          clear();
          return;
        }

        branch.hasElse = true;
        std::swap(m_values, branch.other);
      } else {
        m_values.retain(branch.other);
        m_branches.pop_back();
      }

      return;
    }

    if (std::cmp_not_equal(*indent, m_branches.size())) {
      clear();
      return;
    }

    if (kind == EventCode::Conditional_Branch) {
      if (!validCommandParameters(magic_enum::enum_integer(kind), *params) || params->at(0) == magic_enum::enum_integer(ConditionType::Script)) {
        m_values.clear();
      }

      m_branches.push_back({.other = m_values});
    } else if (kind == EventCode::Control_Variables && validCommandParameters(magic_enum::enum_integer(kind), *params)) {
      const ControlVariables write(std::nullopt, *params);
      if (!writesOnlyRange(write)) {
        m_values.clear();
      } else if (write.operation == VariableControlOperation::_set__del_Set && write.operand == VariableControlOperand::Constant) {
        m_values.assign({.first = write.start, .last = write.end}, write.constant);
      } else {
        m_values.apply(write);
      }
    } else if (kind == EventCode::Get_Location_Info && validCommandParameters(magic_enum::enum_integer(kind), *params)) {
      const GetLocationInfoCommand location(std::nullopt, *params);
      if (location.variable > 0) {
        m_values.assign(location.variable, std::nullopt);
      } else {
        m_values.clear();
      }
    } else if (kind != EventCode::Transfer_Player && kind != EventCode::Event_Dummy && !m_values.empty() && !ReferenceSearch::preservesQuery(kind, *params)) {
      m_values.clear();
    }
  }

  template <typename Command>
  bool resolve(Command& command) const {
    const auto map = m_values.lookup(command.mapId);
    const auto column = m_values.lookup(command.x);
    const auto row = m_values.lookup(command.y);
    if (!map || *map <= 0 || !column || *column < 0 || !row || *row < 0) {
      return false;
    }

    command.mode = TransferMode::Direct;
    command.mapId = *map;
    command.x = *column;
    command.y = *row;
    return true;
  }

  void invalidate() {
    m_values.clear();
  }

private:
  struct Branch {
    QueryVariables<int> other;
    bool hasElse{};
  };

  void clear() {
    m_values.clear();
    m_branches.clear();
  }

  QueryVariables<int> m_values;
  std::vector<Branch> m_branches;
};

struct PageLinks {
  const Source* local;
  int destination{};
  std::span<const Source> sources;
  const MapEventLinks::Locate* locate{};
  const MergeEventSlots* slots{};
  MapSplitLinks* split{};
  const MapEventLinks::Rejoin* rejoin{};
  MapSplitLinks::Command position;
  const Source* querySource{};
  bool custom{}, dynamic{}, unresolved{}, indirect{};
  std::optional<TransferVariables> transfers;

  [[nodiscard]] const std::unordered_map<int, int>& eventIds() const {
    return rejoin != nullptr ? rejoin->eventIds : local->eventIds;
  }

  [[nodiscard]] const Source* sibling(int mapId) const {
    if (rejoin == nullptr) {
      return nullptr;
    }

    const auto piece = rejoin->pieces.find(mapId);
    if (piece == rejoin->pieces.end() || piece->second >= sources.size()) {
      return nullptr;
    }

    return &sources.subspan(piece->second).front();
  }

  bool shift(int& column, int& row, const Source& target) {
    if (locate != nullptr) {
      const auto tile = (*locate)(column, row);
      if (!tile || tile->mapId != destination) {
        if (split != nullptr) {
          // A gap has no owner. Never translate it as a local coordinate.
          split->destinations.emplace(position, tile.value_or(MapEventLinks::Tile{.x = column, .y = row}));
        }

        unresolved = true;
        return false;
      }

      column = tile->x;
      row = tile->y;
      return true;
    }

    const Source* owner = &target;
    if (rejoin != nullptr && rejoin->origin != nullptr) {
      const auto& destinations = rejoin->origin->destinations;
      const auto found = destinations.find(position);
      if (found != destinations.end()) {
        const auto& tile = found->second;
        owner = sibling(tile.mapId);
        if (owner == nullptr) {
          unresolved = true;
          return false;
        }

        column = tile.x;
        row = tile.y;
      }
    }

    querySource = owner;
    const auto shiftedX = static_cast<std::int64_t>(column) + owner->x;
    const auto shiftedY = static_cast<std::int64_t>(row) + owner->y;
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
    if (command.mode == TransferMode::Variable_Designation && (!transfers || !transfers->resolve(command))) {
      dynamic = true;
      return;
    }

    if (command.mode != TransferMode::Direct || command.mapId <= 0) {
      return;
    }

    if (locate != nullptr) {
      if (command.mapId == local->mapId) {
        if (const auto tile = (*locate)(command.x, command.y)) {
          params.at(mapSlot - 1) = magic_enum::enum_integer(TransferMode::Direct);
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
    params.at(mapSlot - 1) = magic_enum::enum_integer(TransferMode::Direct);
    params.at(mapSlot) = command.mapId;
    params.at(mapSlot + 1) = command.x;
    params.at(mapSlot + 2) = command.y;
  }

  int characterTarget(int original, int mapped) {
    if (original > 0 && !eventIds().contains(original)) {
      unresolved = true;
      return missingEventId(original);
    }

    return mapped;
  }

  void character(IEventCommand& command, int& id, Json& slot) {
    const int original = id;
    command.remapReferences(SearchType::Event, eventIds());
    slot = characterTarget(original, id);
  }

  void placeEvent(Json& params) {
    SetEventLocationCommand command(std::nullopt, params);

    switch (command.mode) {
    case TransferMode::Direct:
      // A failed shift leaves the coordinates unchanged. The engine still
      // moves and turns the target, so its event ID must follow the merge.
      shift(command.x, command.y, *local);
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
    command.remapReferences(SearchType::Event, eventIds());
    params.at(0) = characterTarget(target, command.event);
    params.at(2) = command.mode == TransferMode::Exchange_With_Another_Event ? characterTarget(other, command.x) : command.x;
    if (command.mode == TransferMode::Direct) {
      params.at(3) = command.y;
    }
  }

  // A missing event must remain absent even if another placement claims its ID.
  [[nodiscard]] int missingEventId(int id) const {
    if (locate != nullptr) {
      return id;
    }

    if (local->denseEventCount > 0) {
      return id <= local->denseEventCount && local->denseEventCount < std::numeric_limits<int>::max() ? local->denseEventCount + 1 : id;
    }

    if (slots != nullptr) {
      return slots->missingTarget(id);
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

  // Scan backwards once per branch. The preceding branch is a barrier, so
  // even a long run of independent writes is visited only once.
  static Json* assignment(Json& list, std::size_t step) {
    const auto& branch = list.at(step);
    const auto indent = field(branch, "indent");
    const auto test = branch.find("parameters");
    if (!indent || *indent < 0 || test == branch.end() || !integerPrefix(*test, 5) || test->at(0) != magic_enum::enum_integer(ConditionType::Variable)) {
      return nullptr;
    }

    int variable = test->at(1).get<int>();
    while (step > 0) {
      auto& row = list.at(--step);
      if (field(row, "indent") != indent) {
        break;
      }

      const auto kind = code(row);
      if (ReferenceSearch::isComment(kind)) {
        continue;
      }

      const auto params = row.find("parameters");
      if (kind != EventCode::Get_Location_Info && kind != EventCode::Control_Variables) {
        if (params != row.end() && ReferenceSearch::preservesQuery(kind, *params)) {
          continue;
        }

        break;
      }

      if (params == row.end() || !validCommandParameters(magic_enum::enum_integer(kind), *params)) {
        break;
      }

      if (kind == EventCode::Control_Variables) {
        const ControlVariables write(std::nullopt, *params);
        if (const auto input = ReferenceSearch::queryInput(write, variable)) {
          variable = *input;
        } else {
          return write.start == variable && write.end == variable ? &row : nullptr;
        }
      } else {
        const GetLocationInfoCommand location(std::nullopt, *params);
        if (!ReferenceSearch::preservesQuery(location, variable)) {
          return location.variable == variable ? &row : nullptr;
        }
      }
    }

    return nullptr;
  }

  bool compare(const Json& query, Json* next, const std::unordered_map<int, int>& ids, bool eventId = false) {
    const auto indent = field(query, "indent");
    if (next == nullptr || !indent || *indent < 0 || code(*next) != EventCode::Conditional_Branch || field(*next, "indent") != indent) {
      return false;
    }

    const auto params = next->find("parameters");
    if (params == next->end() || !integerPrefix(*params, 5) || params->at(0) != magic_enum::enum_integer(ConditionType::Variable)) {
      return false;
    }

    const ConditionalBranchCommand branch(std::nullopt, *params);
    const auto compared = ReferenceSearch::comparedConstant(branch, branch.variable.id);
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
      if (!shift(command.x, command.y, *local)) {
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
    if (command.type == TileType::Event_ID || (command.type == TileType::Region_ID && !querySource->regionIds.empty())) {
      const auto& ids = command.type == TileType::Event_ID ? eventIds() : querySource->regionIds;
      indirect |= command.source != LocationSource::Direct_designation || !compare(row, next, ids, command.type == TileType::Event_ID);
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
      dynamic |= (command.gameData.rawSource == magic_enum::enum_integer(CharacterDataSource::Map_X) && local->x != 0) ||
                 (command.gameData.rawSource == magic_enum::enum_integer(CharacterDataSource::Map_Y) && local->y != 0);
    } else if (command.gameData.type == GameDataType::Other && command.gameData.value == magic_enum::enum_integer(OtherDataSource::Map_ID)) {
      indirect |= command.operation != VariableControlOperation::_set__del_Set || command.start != command.end || !compare(row, next, {{local->mapId, destination}});
    }
  }

  void remap(EventCode kind, Json& row, Json* next) {
    if (transfers) {
      transfers->observe(kind, row);
    }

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
      if (validCommandParameters(magic_enum::enum_integer(kind), params)) {
        TransferPlayerCommand command(std::nullopt, params);
        transfer(command, params, 1);
      }

      if (transfers) {
        transfers->invalidate();
      }

      break;
    case EventCode::Set_Vehicle_Location:
      if (validCommandParameters(magic_enum::enum_integer(kind), params)) {
        SetVehicleLocationCommand command(std::nullopt, params);
        transfer(command, params, 2);
      }

      break;
    case EventCode::Set_Event_Location:
      if (validCommandParameters(magic_enum::enum_integer(kind), params)) {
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
      if (validCommandParameters(magic_enum::enum_integer(kind), params)) {
        ShowAnimationCommand command(std::nullopt, params);
        character(command, command.character, params.at(0));
      }

      break;
    case EventCode::Show_Balloon_Icon:
      if (validCommandParameters(magic_enum::enum_integer(kind), params)) {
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

std::vector<MapEventLinks::Issue> MapEventLinks::remap(Json& event, int sourceId, int destinationId, std::span<const Source> sources, const Locate& locate, const MergeEventSlots* slots) {
  return remap(event, sourceId, destinationId, sources, locate, slots, nullptr, nullptr);
}

std::vector<MapEventLinks::Issue> MapEventLinks::remap(Json& event, int sourceId, int destinationId, std::span<const Source> sources, const Locate& locate, const MergeEventSlots* slots,
                                                       MapSplitLinks* split, const Rejoin* rejoin) {
  std::vector<Issue> issues;
  const auto local = std::ranges::find(sources, sourceId, &Source::mapId);
  const auto pages = event.find("pages");
  if (pages == event.end() || !pages->is_array() || destinationId <= 0 || local == sources.end()) {
    return {};
  }

  const EditStamp::Loading loading;
  const int id = field(event, "id").value_or(0);

  for (std::size_t pageIndex = 0; pageIndex < pages->size(); ++pageIndex) {
    auto& page = pages->at(pageIndex);
    PageLinks links{.local = &*local, .destination = destinationId, .sources = sources, .locate = locate ? &locate : nullptr, .slots = slots, .split = split, .rejoin = rejoin};
    Issue custom{.eventId = id, .page = pageIndex + 1, .reason = Reason::CustomCommand};
    Issue locations{.eventId = id, .page = pageIndex + 1, .reason = Reason::VariableLocation};
    Issue missing{.eventId = id, .page = pageIndex + 1, .reason = Reason::MissingTarget};
    Issue indirect{.eventId = id, .page = pageIndex + 1, .reason = Reason::IndirectId};
    if (const auto route = page.find("moveRoute"); route != page.end()) {
      if (const auto steps = route->find("list"); steps != route->end() && steps->is_array()) {
        for (std::size_t index = 0; index < steps->size(); ++index) {
          if (code(steps->at(index)) == EventCode::Script_del_Movement) {
            custom.autonomousSteps.push_back(index + 1);
          }
        }
      }
    }

    if (const auto list = page.find("list"); list != page.end() && list->is_array()) {
      const auto usesVariables = [](const Json& row) {
        const auto opcode = field(row, "code");
        const bool vehicle = opcode == magic_enum::enum_integer(EventCode::Set_Vehicle_Location);
        if (!vehicle && opcode != magic_enum::enum_integer(EventCode::Transfer_Player)) {
          return false;
        }

        const auto params = row.find("parameters");
        const std::size_t mode = vehicle ? 1 : 0;
        return params != row.end() && params->is_array() && params->size() > mode && params->at(mode) == magic_enum::enum_integer(TransferMode::Variable_Designation);
      };

      if (std::ranges::any_of(*list, usesVariables)) {
        links.transfers.emplace();
      }

      // Record each reason once per command, even if both operands of an
      // exchange are missing. Count continuation rows and gaps as stored.
      const auto visit = [&](std::size_t index, Json* next) {
        auto& row = list->at(index);
        links.position = {id, pageIndex, index};
        links.querySource = links.local;
        links.remap(code(row), row, next);
        if (std::exchange(links.custom, false)) {
          custom.steps.push_back(index + 1);
        }

        if (std::exchange(links.dynamic, false)) {
          locations.steps.push_back(index + 1);
        }

        if (std::exchange(links.unresolved, false)) {
          missing.steps.push_back(index + 1);
        }

        if (std::exchange(links.indirect, false)) {
          indirect.steps.push_back(index + 1);
        }
      };

      std::size_t first = 0;
      for (std::size_t step = 0; step < list->size(); ++step) {
        auto& branch = list->at(step);
        if (code(branch) != EventCode::Conditional_Branch) {
          continue;
        }

        const auto* source = PageLinks::assignment(*list, step);
        for (; first < step; ++first) {
          visit(first, &list->at(first) == source ? &branch : nullptr);
        }

        visit(step, nullptr);
        first = step + 1;
      }

      for (; first < list->size(); ++first) {
        visit(first, nullptr);
      }
    }

    for (auto* issue : {&custom, &locations, &missing, &indirect}) {
      if (!issue->steps.empty() || !issue->autonomousSteps.empty()) {
        issues.push_back(std::move(*issue));
      }
    }
  }

  return issues;
}
} // namespace rpgm
