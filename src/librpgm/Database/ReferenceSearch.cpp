#include "Database/ReferenceSearch.hpp"

#include "Database/CommandPairs.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/CommonEvent.hpp"
#include "Database/Database.hpp"
#include "Database/Event.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/CommandReference.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/EventCommands/FlashScreen.hpp"
#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/JumpToLabel.hpp"
#include "Database/EventCommands/Label.hpp"
#include "Database/EventCommands/MovePicture.hpp"
#include "Database/EventCommands/Script.hpp"
#include "Database/EventCommands/SetMovementRoute.hpp"
#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/EventCommands/SetWeatherEffect.hpp"
#include "Database/EventCommands/ShakeScreen.hpp"
#include "Database/EventCommands/ShowAnimation.hpp"
#include "Database/EventCommands/ShowBalloonIcon.hpp"
#include "Database/EventCommands/TintPicture.hpp"
#include "Database/EventCommands/TintScreen.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Database/Globals.hpp"
#include "Database/MovementRoute.hpp"
#include "Database/SearchResult.hpp"
#include "Database/TrackedVector.hpp"
#include "Database/Troop.hpp"
#include "Database/Troops.hpp"
#include <algorithm>
#include <cstddef>
#include <functional>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {
void visitLoadedEvents(const ReferenceSearchData* data, const auto& visit) {
  auto* db = Database::instance();
  if (db == nullptr || (data != nullptr && data->owner.lock().get() != db)) {
    return;
  }

  if (data != nullptr) {
    for (const auto& [mapId, map] : data->maps) {
      if (map.events) {
        for (const auto& [eventId, event] : *map.events) {
          visit(mapId, event);
        }
      }
    }
  }

  if (!db->mapInfos) {
    return;
  }

  for (const auto& info : db->mapInfos->mapInfos()) {
    // Calling map() on an unloaded entry would enqueue a file read.
    if (!info || info->id() <= 0 || !info->mapLoaded() || (data != nullptr && !data->typedMaps.contains(info->id()))) {
      continue;
    }
    const int mapId = info->id();
    for (const auto& event : info->map()->events()) {
      if (event && event->id() > 0) {
        visit(mapId, *event);
      }
    }
  }
}

bool preservesDestination(EventCode code) {
  switch (code) {
  case EventCode::Control_Timer:
  case EventCode::Change_Gold:
  case EventCode::Change_Items:
  case EventCode::Change_Weapons:
  case EventCode::Change_Armors:
  case EventCode::Change_Battle_BGM:
  case EventCode::Change_Victory_ME:
  case EventCode::Change_Defeat_ME:
  case EventCode::Change_Vehicle_BGM:
  case EventCode::Change_Name:
  case EventCode::Change_Actor_Images:
  case EventCode::Change_Vehicle_Image:
  case EventCode::Change_Nickname:
  case EventCode::Change_Profile:
  case EventCode::Change_Save_Access:
  case EventCode::Change_Menu_Access:
  case EventCode::Change_Encounter:
  case EventCode::Change_Formation_Access:
  case EventCode::Change_Window_Color:
  case EventCode::Change_Transparency:
  case EventCode::Change_Player_Followers:
  case EventCode::Set_Event_Location:
  case EventCode::Set_Vehicle_Location:
  case EventCode::Control_Switches:
  case EventCode::Control_Self_Switch:
  case EventCode::Comment:
  case EventCode::Next_Comment:
  case EventCode::Show_Picture:
  case EventCode::Rotate_Picture:
  case EventCode::Erase_Picture:
  case EventCode::Change_Map_Display_Name:
  case EventCode::Change_Battle_Back:
  case EventCode::Change_Parallax:
  case EventCode::Play_BGM:
  case EventCode::Fadeout_BGM:
  case EventCode::Save_BGM:
  case EventCode::Resume_BGM:
  case EventCode::Play_BGS:
  case EventCode::Fadeout_BGS:
  case EventCode::Play_ME:
  case EventCode::Play_SE:
  case EventCode::Stop_SE:
    return true;
  default:
    return false;
  }
}

using CommandList = TrackedVector<std::shared_ptr<IEventCommand>>;

template <typename Effect>
bool runsWithoutWaiting(const IEventCommand& row) {
  const auto* effect = dynamic_cast<const Effect*>(&row);
  return effect != nullptr && !effect->waitForCompletion;
}

template <typename Effect>
bool runsWithoutWaiting(const nlohmann::ordered_json& parameters) {
  return !Effect(std::nullopt, parameters).waitForCompletion;
}

bool immediateEffect(EventCode code, const auto& row) {
  switch (code) {
  case EventCode::Show_Animation:
    return runsWithoutWaiting<ShowAnimationCommand>(row);
  case EventCode::Show_Balloon_Icon:
    return runsWithoutWaiting<ShowBalloonIconCommand>(row);
  case EventCode::Move_Picture:
    return runsWithoutWaiting<MovePictureCommand>(row);
  case EventCode::Tint_Picture:
    return runsWithoutWaiting<TintPictureCommand>(row);
  case EventCode::Tint_Screen:
    return runsWithoutWaiting<TintScreenCommand>(row);
  case EventCode::Flash_Screen:
    return runsWithoutWaiting<FlashScreenCommand>(row);
  case EventCode::Shake_Screen:
    return runsWithoutWaiting<ShakeScreenCommand>(row);
  case EventCode::Set_Weather_Effect:
    return runsWithoutWaiting<SetWeatherEffectCommand>(row);
  default:
    return false;
  }
}

bool preservesValue(const IEventCommand& row) {
  switch (row.code()) {
  case EventCode::Set_Movement_Route: {
    const auto* command = dynamic_cast<const SetMovementRouteCommand*>(&row);
    if (command == nullptr || command->route.wait() || command->route.list().empty()) {
      return false;
    }

    return std::ranges::all_of(command->route.list(), [](const auto& step) {
      return step && step->code() != EventCode::Script_del_Movement;
    });
  }
  case EventCode::Movement_Route_Step: {
    const auto* display = dynamic_cast<const MovementRouteStepCommand*>(&row);
    return display != nullptr && display->step && display->step->code() != EventCode::Script_del_Movement;
  }
  default:
    return preservesDestination(row.code()) || immediateEffect(row.code(), row);
  }
}

int destinationVariable(const IEventCommand& row) {
  if (const auto* transfer = dynamic_cast<const TransferPlayerCommand*>(&row); transfer != nullptr && transfer->mode == TransferMode::Variable_Designation) {
    return transfer->mapId;
  }

  if (const auto* vehicle = dynamic_cast<const SetVehicleLocationCommand*>(&row); vehicle != nullptr && vehicle->mode == TransferMode::Variable_Designation) {
    return vehicle->mapId;
  }

  return 0;
}

struct JumpRange {
  int first;
  int last;
};

struct MapAssignment {
  int step;
  int indent;
  bool matches;
};

// Match only a player position read with an optional integer tile offset.
// Never evaluate script operands while searching a project.
bool readsPlayerPosition(std::string_view expression) {
  const auto trim = [](std::string_view text) {
    constexpr std::string_view spaces = " \t\r\n";
    const auto first = text.find_first_not_of(spaces);
    if (first == std::string_view::npos) {
      return std::string_view{};
    }

    return text.substr(first, text.find_last_not_of(spaces) - first + 1);
  };

  const auto position = [](std::string_view value) {
    return value == "$gamePlayer._x" || value == "$gamePlayer._y" || value == "$gamePlayer.x" || value == "$gamePlayer.y";
  };

  const auto offset = [](std::string_view value) {
    return !value.empty() && value.find_first_not_of("0123456789") == std::string_view::npos;
  };

  expression = trim(expression);
  if (expression.starts_with('(') && expression.ends_with(')')) {
    expression = trim(expression.substr(1, expression.size() - 2));
  }

  for (const std::string_view comparison : {"<=", ">=", "===", "==", "!==", "!=", "<", ">"}) {
    const auto split = expression.find(comparison);
    if (split != std::string_view::npos) {
      return position(trim(expression.substr(0, split))) && offset(trim(expression.substr(split + comparison.size())));
    }
  }

  const auto sign = expression.find_first_of("+-");
  if (sign == std::string_view::npos) {
    return position(expression);
  }

  const auto left = trim(expression.substr(0, sign));
  const auto right = trim(expression.substr(sign + 1));
  return (position(left) && offset(right)) || (offset(left) && position(right));
}

// Coordinate writes can leave the destination intact. Discard a branch-local
// assignment when execution leaves its scope, including the transition to Else.
std::unordered_set<int> destinationSteps(const CommandList& list, int mapId) {
  std::unordered_map<std::string, JumpRange> jumps;
  std::set<int> variables;
  CommandParser::visitRows(list, [&](const auto& row, int step) {
    if (const auto* jump = dynamic_cast<const JumpToLabelCommand*>(row.get())) {
      jumps.try_emplace(jump->label, step, step).first->second.last = step;
    } else if (const int variable = destinationVariable(*row); variable > 0) {
      variables.insert(variable);
    } else if (const auto* write = dynamic_cast<const ControlVariables*>(row.get());
               write && write->operation == VariableControlOperation::_set__del_Set && write->operand == VariableControlOperand::Variable && write->variable > 0) {
      variables.insert(write->variable);
    }
  });

  std::unordered_set<int> steps;
  using Assignments = std::unordered_map<int, MapAssignment>;

  Assignments assignments;
  std::map<int, Assignments> branches;
  int expected = 0;
  CommandParser::visitRows(list, [&](const auto& row, int step) {
    const int indent = row->indent().value_or(-1);
    if (step != expected || indent < 0) {
      assignments.clear();
      branches.clear();
    }

    expected = step + 1;
    if (indent < 0) {
      return;
    }

    const auto code = row->code();
    branches.erase(branches.upper_bound(indent), branches.end());
    const auto branch = branches.find(indent);
    if (branch != branches.end()) {
      auto& other = branch->second;
      if (code == EventCode::Else) {
        // Else starts with the incoming variables. Save the completed true
        // arm in their place for the join at End.
        assignments.swap(other);
      } else {
        if (code == EventCode::End) {
          // Without Else, the skipped path still has the incoming values.
          // Only retain variables with a known destination on both paths.
          std::erase_if(assignments, [&](const auto& entry) {
            return !other.contains(entry.first);
          });

          for (auto& [variable, value] : assignments) {
            const auto& alternative = other.at(variable);
            if (value.step != alternative.step) {
              value = {.step = step, .indent = indent, .matches = value.matches || alternative.matches};
            }
          }
        }

        branches.erase(branch);
      }
    }

    std::erase_if(assignments, [indent](const auto& entry) {
      return entry.second.indent > indent;
    });

    if (const auto* control = dynamic_cast<const ControlVariables*>(row.get()); control != nullptr) {
      if (control->start <= 0 || control->end < control->start || !magic_enum::enum_contains(control->operation) || !magic_enum::enum_contains(control->operand) ||
          (control->operand == VariableControlOperand::Script && !readsPlayerPosition(control->script))) {
        assignments.clear();
        return;
      }

      // Both engines read the operand once, even if the write range includes its source.
      std::optional<MapAssignment> value;
      if (control->operation == VariableControlOperation::_set__del_Set) {
        if (control->operand == VariableControlOperand::Constant && control->constant > 0) {
          value = MapAssignment{.step = step, .indent = indent, .matches = control->constant == mapId};
        } else if (control->operand == VariableControlOperand::Variable) {
          if (const auto source = assignments.find(control->variable); source != assignments.end()) {
            value = MapAssignment{.step = step, .indent = indent, .matches = source->second.matches};
          }
        }
      }

      // Limit wide ranges to variables read by transfers or copies.
      for (auto target = variables.lower_bound(control->start); target != variables.end() && *target <= control->end; ++target) {
        if (value) {
          assignments.insert_or_assign(*target, *value);
        } else {
          assignments.erase(*target);
        }
      }

      return;
    }

    if (code == EventCode::Get_Location_Info) {
      std::erase_if(assignments, [&](const auto& entry) {
        return !ReferenceSearch::preservesQuery(*row, entry.first);
      });

      return;
    }

    // A vehicle reads its destination immediately and leaves the variables
    // available to the next command. A player transfer waits after the read.
    if (code == EventCode::Transfer_Player || code == EventCode::Set_Vehicle_Location) {
      const auto target = assignments.find(destinationVariable(*row));
      if (target != assignments.end() && target->second.matches) {
        steps.insert(step);
      }
    }

    if (preservesValue(*row) || code == EventCode::End || code == EventCode::Else || code == EventCode::Event_Dummy || code == EventCode::Jump_To_Label) {
      return;
    }

    if (const auto* branch = dynamic_cast<const ConditionalBranchCommand*>(row.get()); branch != nullptr) {
      if (!magic_enum::enum_contains(branch->type) || (branch->type == ConditionType::Script && !readsPlayerPosition(branch->script))) {
        assignments.clear();
      } else {
        branches.emplace(indent, assignments);
      }

      return;
    }

    if (const auto* label = dynamic_cast<const LabelCommand*>(row.get())) {
      // A jump from outside this interval could bypass the assignment.
      if (const auto incoming = jumps.find(label->label); incoming != jumps.end()) {
        std::erase_if(assignments, [&](const auto& entry) {
          return incoming->second.first < entry.second.step || incoming->second.last > step;
        });
      }

      return;
    }

    assignments.clear();
  });

  return steps;
}

struct RowContext {
  std::reference_wrapper<const CommandList> list;
  int step{};
  std::optional<std::unordered_set<int>> destinations;
  std::vector<const IEventCommand*> writes;
  ScriptCommand* script{};
  size_t index{};
  std::vector<bool> hits;

  bool matches(IEventCommand& command, int id, SearchType type) {
    if (type == SearchType::Map && id > 0 && (command.code() == EventCode::Transfer_Player || command.code() == EventCode::Set_Vehicle_Location) && destinationVariable(command) > 0) {
      if (!destinations) {
        destinations = destinationSteps(list.get(), id);
      }

      return destinations->contains(step);
    }

    if (script == nullptr || (type != SearchType::Variable && type != SearchType::Switch)) {
      const IEventCommand* source = nullptr;
      std::optional<int> sourceSlot;
      if (!writes.empty() && command.code() == EventCode::Conditional_Branch && (type == SearchType::Map || type == SearchType::Event)) {
        const auto* branch = dynamic_cast<const ConditionalBranchCommand*>(&command);
        if (branch != nullptr && branch->type == ConditionType::Variable) {
          int variable = branch->variable.id;
          for (const auto* write : std::views::reverse(writes)) {
            if (const auto input = ReferenceSearch::queryInput(*write, variable)) {
              variable = *input;
            } else {
              source = write;
              sourceSlot = variable;
              break;
            }
          }
        }
      }

      return ReferenceSearch::matchesTarget(command, source, id, type, sourceSlot);
    }

    // One scan per group, even when several continuation rows match.
    if (hits.empty()) {
      CommandReference(type, id).script(*script, &hits);
    }

    return index < hits.size() && hits.at(index);
  }
};

void visitCommandRows(const auto& commands, const auto& visit) {
  RowContext context{.list = commands};
  int expected = 0;
  CommandParser::visitRows(commands, [&](const auto& command, int step) {
    if (step != expected || (!context.writes.empty() && context.writes.back()->indent() != command->indent())) {
      context.writes.clear();
    }

    if (step == expected && context.script != nullptr && command->code() == EventCode::Next_Script) {
      ++context.index;
    } else {
      context.script = command->code() == EventCode::Script ? dynamic_cast<ScriptCommand*>(command.get()) : nullptr;
      context.index = 0;
      context.hits.clear();
    }

    context.step = step;
    visit(command, step, context);
    if (command->code() == EventCode::Control_Variables || command->code() == EventCode::Get_Location_Info) {
      context.writes.push_back(command.get());
    } else if (!preservesValue(*command)) {
      context.writes.clear();
    }

    expected = step + 1;
  });
}

void visitMatchingCommands(const auto& commands, const auto& matches, const auto& visit) {
  visitCommandRows(commands, [&](const auto& command, int step, RowContext& context) {
    if (matches(*command, context)) {
      visit(command, step);
    }
  });
}

bool matchesCommand(const SearchResult& result, const auto& matches) {
  const auto selected = result.getCommand();
  const auto check = [&](const auto& list) {
    bool found = false;
    visitCommandRows(list, [&](const auto& row, int step, RowContext& context) {
      if (step == result.getStep() && row == selected) {
        found = matches(*row, context);
      }
    });

    return found;
  };

  if (result.resultSource() == SearchResult::ResultSource::CommonEvent) {
    const auto* common = result.getCommonEvent();
    return common != nullptr && check(common->commands());
  }

  if (result.resultSource() == SearchResult::ResultSource::TroopPage) {
    const auto* troop = result.getTroop();
    const int page = result.getPage();
    return troop != nullptr && page >= 0 && page < std::ssize(troop->pages()) && check(troop->pages().at(page).list());
  }

  const auto* event = result.getEvent();
  const auto* page = event != nullptr ? event->page(result.getPage()) : nullptr;
  return page != nullptr && check(page->list());
}

void findCommands(const ReferenceSearchData* data, std::vector<SearchResult>& results, const auto& matches) {
  results.clear();
  visitLoadedEvents(data, [&](int mapId, const Event& event) {
    int index = 0;
    for (const auto& page : event.pages()) {
      visitMatchingCommands(page.list(), matches, [&](const auto& command, int step) {
        results.emplace_back(mapId, event.id(), command, index, step);
      });
      ++index;
    }
  });
}

bool matchesCondition(const Troop::Conditions& condition, int id, SearchType type) {
  return id > 0 && ((type == SearchType::Actor && condition.actorValid() && condition.actorId() == id) || (type == SearchType::Switch && condition.switchValid() && condition.switchId() == id));
}

void findTroops(const ReferenceSearchData* data, std::vector<SearchResult>& results, int id, SearchType type, const auto& matchesRow) {
  results.clear();
  const auto* db = Database::instance();
  if (!db || (data && data->owner.lock().get() != db) || type == SearchType::Event) {
    return;
  }

  const auto* group = data != nullptr ? data->troops.get() : nullptr;
  if (group == nullptr && db->troops) {
    group = &*db->troops;
  }

  if (!group) {
    return;
  }

  for (const auto& troop : group->troops()) {
    if (!troop.isValid() || troop.id() <= 0) {
      continue;
    }

    if (type == SearchType::Enemy && id > 0) {
      int slot = 0;
      for (const auto& member : troop.members()) {
        if (member.enemyId() == id) {
          results.push_back(SearchResult::troopMember(troop.id(), slot));
        }

        ++slot;
      }
    }

    int index = 0;
    for (const auto& page : troop.pages()) {
      if (matchesCondition(page.conditions(), id, type)) {
        results.push_back(SearchResult::troopPage(troop.id(), index));
      }

      visitMatchingCommands(page.list(), matchesRow, [&](const auto& command, int step) {
        results.push_back(SearchResult::troopPage(troop.id(), index, command, step));
      });

      ++index;
    }
  }
}

void findCommonEvents(ReferenceSearchData* data, std::vector<SearchResult>& results, const auto& matches, const auto& matchesRow, SearchResult::CommonField field) {
  results.clear();
  auto* db = Database::instance();
  if (db == nullptr || (data != nullptr && data->owner.lock().get() != db)) {
    return;
  }
  auto* common = data != nullptr ? data->commonEvents.get() : nullptr;
  if (common == nullptr && db->commonEvents) {
    common = &*db->commonEvents;
  }

  if (common == nullptr) {
    return;
  }

  for (auto& event : common->events()) {
    if (!event || event->id() <= 0) {
      continue;
    }

    if (matches(*event)) {
      results.emplace_back(event->id(), magic_enum::enum_integer(field));
    }

    visitMatchingCommands(event->commands(), matchesRow, [&](const auto& command, int step) {
      results.emplace_back(event->id(), command, step);
    });
  }
}

void findProperties(const ReferenceSearchData* data, std::vector<SearchResult>& results, SpecialDataParent parent, int target, SearchType type, auto& group, const auto& rows, const auto& fields,
                    auto snapshot) {
  const auto inspect = [&](int id, auto& values) {
    if (id <= 0) {
      return;
    }

    int slot = 0;
    for (auto& value : values) {
      if (value.hasReference(target, type)) {
        results.emplace_back(parent, id, slot);
      }
      ++slot;
    }
  };

  if (data != nullptr && data->records.contains(parent)) {
    for (auto& [id, record] : *data->records.at(parent)) {
      inspect(id, record.*snapshot);
    }
  } else if (group) {
    for (auto& record : rows(*group)) {
      inspect(record.id(), fields(record));
    }
  }
}
} // namespace

std::optional<int> ReferenceSearch::comparedConstant(const ConditionalBranchCommand& branch, int variable) {
  const auto& test = branch.variable;
  if (variable <= 0 || branch.type != ConditionType::Variable || test.id != variable || test.source != VariableComparisonSource::Constant ||
      (test.comparison != VariableComparisonType::_set__del_Equal_To && test.comparison != VariableComparisonType::_not__set__del_Not_Equal_to)) {
    return {};
  }

  return test.constant; // NOLINT(cppcoreguidelines-pro-type-union-access) The comparison source selects this member.
}

bool ReferenceSearch::isComment(EventCode code) {
  return code == EventCode::Comment || code == rpgm::CommandPairs::continuation(EventCode::Comment);
}

bool ReferenceSearch::preservesQuery(EventCode code, const nlohmann::ordered_json& parameters) {
  if (!validCommandParameters(magic_enum::enum_integer(code), parameters)) {
    return false;
  }

  // Inspect route steps in place. Building a second route would parse and
  // allocate every step again while scanning a serialized page.
  const auto scripted = [](const nlohmann::ordered_json& step) {
    return step.at("code") == magic_enum::enum_integer(EventCode::Script_del_Movement);
  };
  if (code == EventCode::Set_Movement_Route) {
    const auto& route = parameters.at(1);
    return !route.value("wait", false) && std::ranges::none_of(route.at("list"), scripted);
  }

  if (code == EventCode::Movement_Route_Step) {
    return !scripted(parameters.front());
  }

  return preservesDestination(code) || immediateEffect(code, parameters);
}

bool ReferenceSearch::preservesQuery(const IEventCommand& row, int variable) {
  if (const auto* location = dynamic_cast<const GetLocationInfoCommand*>(&row)) {
    return location->variable > 0 && location->variable != variable && magic_enum::enum_contains(location->type) && magic_enum::enum_contains(location->source);
  }

  const auto* write = dynamic_cast<const ControlVariables*>(&row);
  if (write == nullptr || write->start <= 0 || write->end < write->start || (variable >= write->start && variable <= write->end) || !magic_enum::enum_contains(write->operation)) {
    return false;
  }

  // A script can change variables outside the destination range.
  switch (write->operand) {
  case VariableControlOperand::Constant:
  case VariableControlOperand::Random:
  case VariableControlOperand::Variable:
    return true;
  case VariableControlOperand::Game_Data:
    return magic_enum::enum_contains(write->gameData.type);
  default:
    return false;
  }
}

std::optional<int> ReferenceSearch::queryInput(const IEventCommand& row, int variable) {
  if (preservesQuery(row, variable)) {
    return variable;
  }

  // Both engines read the source once before assigning the inclusive range.
  const auto* copy = dynamic_cast<const ControlVariables*>(&row);
  if (copy != nullptr && copy->operation == VariableControlOperation::_set__del_Set && copy->operand == VariableControlOperand::Variable && copy->variable > 0 && copy->start > 0 &&
      copy->start <= variable && variable <= copy->end) {
    return copy->variable;
  }

  return {};
}

bool ReferenceSearch::matchesTarget(IEventCommand& row, const IEventCommand* previous, int id, SearchType type, std::optional<int> sourceSlot) {
  if (row.hasRowReference(id, type)) {
    return true;
  }

  if (id <= 0 || previous == nullptr || (type != SearchType::Map && type != SearchType::Event) || row.code() != EventCode::Conditional_Branch || row.indent().value_or(-1) < 0 ||
      row.indent() != previous->indent()) {
    return false;
  }

  const auto* branch = dynamic_cast<const ConditionalBranchCommand*>(&row);
  if (branch == nullptr || comparedConstant(*branch, branch->variable.id) != id) {
    return false;
  }

  const int slot = sourceSlot.value_or(branch->variable.id);
  if (type == SearchType::Event) {
    const auto* location = dynamic_cast<const GetLocationInfoCommand*>(previous);
    return location != nullptr && location->type == TileType::Event_ID && location->source == LocationSource::Direct_designation && location->x >= 0 && location->y >= 0 && location->variable == slot;
  }

  const auto* control = dynamic_cast<const ControlVariables*>(previous);
  if (control == nullptr || control->operation != VariableControlOperation::_set__del_Set || control->start != control->end || control->operand != VariableControlOperand::Game_Data ||
      control->gameData.type != GameDataType::Other) {
    return false;
  }

  // Game Data stores the Other selector as an integer operand.
  const int selector = control->gameData.value; // NOLINT(cppcoreguidelines-pro-type-union-access) Active member set by ControlVariables.
  return selector == magic_enum::enum_integer(OtherDataSource::Map_ID) && control->start == slot;
}

bool ReferenceSearch::matches(const SearchResult& result, int id, SearchType type) {
  if (result.getCommand()) {
    return matchesCommand(result, [&](IEventCommand& command, RowContext& context) {
      return context.matches(command, id, type);
    });
  }

  switch (result.resultSource()) {
  case SearchResult::ResultSource::TroopMember: {
    const auto* troop = result.getTroop();
    const int slot = result.getDataId();
    return troop != nullptr && type == SearchType::Enemy && id > 0 && slot >= 0 && slot < std::ssize(troop->members()) && troop->members().at(slot).enemyId() == id;
  }
  case SearchResult::ResultSource::TroopPage: {
    const auto* troop = result.getTroop();
    const int page = result.getPage();
    return troop != nullptr && result.getStep() < 0 && page >= 0 && page < std::ssize(troop->pages()) && matchesCondition(troop->pages().at(page).conditions(), id, type);
  }
  case SearchResult::ResultSource::MapProperty:
    return result.matchesMapProperty(id, type);
  case SearchResult::ResultSource::Event: {
    const auto* event = result.getEvent();
    return event != nullptr && event->isConditionalReference(id, type).contains(result.getPage());
  }
  case SearchResult::ResultSource::CommonEvent: {
    auto* common = result.getCommonEvent();
    return result.isTrigger() && common != nullptr && common->hasReference(id, type);
  }
  case SearchResult::ResultSource::Special:
    return result.property(id, type).has_value();
  }

  return false;
}

bool ReferenceSearch::matches(const SearchResult& result, const std::string& text, SearchType type) {
  if (result.getCommand()) {
    return matchesCommand(result, [&](IEventCommand& command, const RowContext&) {
      return command.hasRowReference(text, type);
    });
  }

  if (result.resultSource() == SearchResult::ResultSource::Event && result.getPage() < 0) {
    auto* event = result.getEvent();
    return event != nullptr && event->hasStringReference(text, type);
  }

  if (result.resultSource() == SearchResult::ResultSource::CommonEvent && result.getStep() == magic_enum::enum_integer(SearchResult::CommonField::Name)) {
    auto* common = result.getCommonEvent();
    return common != nullptr && common->hasStringReference(text, type);
  }

  return false;
}

void ReferenceSearch::findAllReferences(int targetId, SearchType type) {
  m_maps.clear();
  auto* db = Database::instance();
  if (targetId > 0 && (type == SearchType::Tileset || type == SearchType::Troop) && db != nullptr && (!m_data || m_data->owner.lock().get() == db)) {
    const auto collect = [&](int mapId, const ReferenceSearchData::MapLinks& links) {
      if (type == SearchType::Tileset) {
        if (links.tileset == targetId) {
          m_maps.push_back(SearchResult::mapProperty(mapId, std::nullopt));
        }

        return;
      }

      for (std::size_t row = 0; row < links.troops.size() && std::in_range<int>(row); ++row) {
        if (links.troops.at(row) == targetId) {
          m_maps.push_back(SearchResult::mapProperty(mapId, static_cast<int>(row)));
        }
      }
    };

    if (m_data) {
      for (const auto& [mapId, map] : m_data->maps) {
        collect(mapId, map.links);
      }
    }

    if (db->mapInfos) {
      for (const auto& info : db->mapInfos->mapInfos()) {
        if (info && info->id() > 0 && info->mapLoaded() && (!m_data || m_data->typedMaps.contains(info->id()))) {
          collect(info->id(), ReferenceSearchData::MapLinks::read(*info->map()));
        }
      }
    }

    attach(m_maps);
  }

  m_results.clear();
  visitLoadedEvents(m_data.get(), [&](int mapId, const Event& event) {
    for (const auto& [page, matched] : event.isConditionalReference(targetId, type)) {
      if (matched) {
        m_results.emplace_back(mapId, event.id(), page);
      }
    }
  });
  attach(m_results);
  searchAllListsByTarget(targetId, type);
  searchAllCommonByTarget(targetId, type);
  findTroops(m_data.get(), m_troops, targetId, type, [&](auto& command, RowContext& context) {
    return context.matches(command, targetId, type);
  });
  attach(m_troops);
  searchAllEffectsByTarget(targetId, type);
  searchAllTraitsByTarget(targetId, type);
  searchLearnings(targetId, type);
}

void ReferenceSearch::findAllReferences(const std::string& text, SearchType type) {
  m_maps.clear();
  clear();
  if (type == SearchType::EventName) {
    visitLoadedEvents(m_data.get(), [&](int mapId, const Event& event) {
      if (event.name().contains(text)) {
        m_results.emplace_back(mapId, event.id(), -1);
      }
    });
  }
  attach(m_results);
  searchAllListsByText(text, type);
  searchAllCommonByText(text, type);
  findTroops(m_data.get(), m_troops, 0, type, [&](auto& command, const RowContext&) {
    return command.hasRowReference(text, type);
  });
  attach(m_troops);
}

void ReferenceSearch::searchAllListsByTarget(int id, SearchType type) {
  findCommands(m_data.get(), m_list, [&](auto& command, RowContext& context) {
    return context.matches(command, id, type);
  });
  attach(m_list);
}

void ReferenceSearch::searchAllListsByText(const std::string& text, SearchType type) {
  findCommands(m_data.get(), m_list, [&](auto& command, const RowContext&) {
    return command.hasRowReference(text, type);
  });
  attach(m_list);
}

void ReferenceSearch::searchAllCommonByTarget(int id, SearchType type) {
  findCommonEvents(
      m_data.get(), m_common,
      [&](auto& object) {
        return object.hasReference(id, type);
      },
      [&](auto& command, RowContext& context) {
        return context.matches(command, id, type);
      },
      SearchResult::CommonField::Trigger);
  attach(m_common);
}

void ReferenceSearch::searchAllCommonByText(const std::string& text, SearchType type) {
  findCommonEvents(
      m_data.get(), m_common,
      [&](auto& object) {
        return object.hasStringReference(text, type);
      },
      [&](auto& command, const RowContext&) {
        return command.hasRowReference(text, type);
      },
      SearchResult::CommonField::Name);
  attach(m_common);
}

void ReferenceSearch::searchAllEffectsByTarget(int id, SearchType type) {
  m_effects.clear();
  auto* db = Database::instance();
  if (db == nullptr || (m_data && m_data->owner.lock().get() != db) || (type != SearchType::CommonEvent && type != SearchType::Skill && type != SearchType::State)) {
    return;
  }

  const auto inspect = [&](SpecialDataParent parent, auto& group, const auto& rows) {
    findProperties(
        m_data.get(), m_effects, parent, id, type, group, rows,
        [](auto& record) -> auto& {
          return record.effects();
        },
        &ReferenceSearchData::Record::effects);
  };
  inspect(SpecialDataParent::Skills, db->skills, [](auto& value) -> auto& {
    return value.skills();
  });
  inspect(SpecialDataParent::Items, db->items, [](auto& value) -> auto& {
    return value.items();
  });

  attach(m_effects);
}

void ReferenceSearch::searchLearnings(int target, SearchType type) {
  m_learnings.clear();
  const auto* db = Database::instance();
  if (target <= 0 || type != SearchType::Skill || db == nullptr || (m_data && m_data->owner.lock().get() != db)) {
    return;
  }

  const auto inspect = [&](int id, const auto& skills, auto skillId) {
    for (std::size_t slot = 0; slot < skills.size() && std::in_range<int>(slot); ++slot) {
      if (skillId(skills.at(slot)) == target) {
        m_learnings.push_back(SearchResult::learning(id, static_cast<int>(slot), target));
      }
    }
  };

  if (m_data && m_data->records.contains(SpecialDataParent::Classes)) {
    if (const auto& records = m_data->records.at(SpecialDataParent::Classes)) {
      for (const auto& [id, record] : *records) {
        inspect(id, record.learnings, [](const auto& skill) {
          return skill.skillId;
        });
      }
    }
  } else if (db->classes) {
    for (const auto& job : db->classes->classes()) {
      if (job.id() > 0 && job.isValid()) {
        inspect(job.id(), job.learnings(), [](const auto& skill) {
          return skill.skillId();
        });
      }
    }
  }

  attach(m_learnings);
}

void ReferenceSearch::searchAllTraitsByTarget(int id, SearchType type) {
  m_traits.clear();
  auto* db = Database::instance();
  if (db == nullptr || (m_data && m_data->owner.lock().get() != db) || (type != SearchType::Skill && type != SearchType::State)) {
    return;
  }

  const auto inspect = [&](SpecialDataParent parent, auto& group, const auto& rows) {
    findProperties(
        m_data.get(), m_traits, parent, id, type, group, rows,
        [](auto& record) -> auto& {
          return record.traits();
        },
        &ReferenceSearchData::Record::traits);
  };
  inspect(SpecialDataParent::Actors, db->actors, [](auto& value) -> auto& {
    return value.actorList();
  });
  inspect(SpecialDataParent::Classes, db->classes, [](auto& value) -> auto& {
    return value.classes();
  });
  inspect(SpecialDataParent::Weapon, db->weapons, [](auto& value) -> auto& {
    return value.weapons();
  });
  inspect(SpecialDataParent::Armor, db->armors, [](auto& value) -> auto& {
    return value.armors();
  });
  inspect(SpecialDataParent::Enemies, db->enemies, [](auto& value) -> auto& {
    return value.enemies();
  });
  inspect(SpecialDataParent::States, db->states, [](auto& value) -> auto& {
    return value.states();
  });

  attach(m_traits);
}
