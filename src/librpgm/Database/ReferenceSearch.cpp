#include "Database/ReferenceSearch.hpp"

#include "Database/CommandPairs.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommonEvent.hpp"
#include "Database/Database.hpp"
#include "Database/Event.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/CommandReference.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/Script.hpp"
#include "Database/Globals.hpp"
#include "Database/SearchResult.hpp"
#include "Database/Troop.hpp"
#include "Database/Troops.hpp"
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <ranges>
#include <string>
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

struct RowContext {
  std::vector<const IEventCommand*> writes;
  ScriptCommand* script{};
  size_t index{};
  std::vector<bool> hits;

  bool matches(IEventCommand& command, int id, SearchType type) {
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
  RowContext context;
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

    visit(command, step, context);
    if (command->code() == EventCode::Control_Variables || command->code() == EventCode::Get_Location_Info) {
      context.writes.push_back(command.get());
    } else if (!ReferenceSearch::isComment(command->code())) {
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
