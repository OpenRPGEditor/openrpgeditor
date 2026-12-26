#include "Database/ReferenceSearch.hpp"

#include "Database/CommandParser.hpp"
#include "Database/Database.hpp"

namespace {
void visitLoadedEvents(const ReferenceSearchData* data, const auto& visit) {
  auto* db = Database::instance();
  if (!db || (data && data->owner.lock().get() != db)) {
    return;
  }
  if (data) {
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
    if (!info || info->id() <= 0 || !info->mapLoaded() || (data && !data->typedMaps.contains(info->id()))) {
      continue;
    }
    for (const auto& event : info->map()->events()) {
      if (event && event->id() > 0) {
        visit(info->id(), *event);
      }
    }
  }
}

void visitMatchingCommands(const auto& commands, const auto& matches, const auto& visit) {
  CommandParser::visitRows(commands, [&](const auto& command, int step) {
    if (matches(*command)) {
      visit(command, step);
    }
  });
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

void findCommonEvents(ReferenceSearchData* data, std::vector<SearchResult>& results, const auto& matches, const auto& matchesRow, int metadataStep) {
  results.clear();
  auto* db = Database::instance();
  if (!db || (data && data->owner.lock().get() != db)) {
    return;
  }
  auto* common = data && data->commonEvents ? data->commonEvents.get() : db->commonEvents ? &*db->commonEvents : nullptr;
  if (!common) {
    return;
  }
  for (auto& event : common->events()) {
    if (!event || event->id() <= 0) {
      continue;
    }
    if (matches(*event)) {
      results.emplace_back(event->id(), metadataStep);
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

  if (data && data->records.contains(parent)) {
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

void ReferenceSearch::findAllReferences(int targetId, SearchType type) {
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
  searchAllEffectsByTarget(targetId, type);
  searchAllTraitsByTarget(targetId, type);
}

void ReferenceSearch::findAllReferences(const std::string& text, SearchType type) {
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
}

void ReferenceSearch::searchAllListsByTarget(int id, SearchType type) {
  findCommands(m_data.get(), m_list, [&](auto& command) {
    return command.hasRowReference(id, type);
  });
  attach(m_list);
}

void ReferenceSearch::searchAllListsByText(const std::string& text, SearchType type) {
  findCommands(m_data.get(), m_list, [&](auto& command) {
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
      [&](auto& command) {
        return command.hasRowReference(id, type);
      },
      -2);
  attach(m_common);
}

void ReferenceSearch::searchAllCommonByText(const std::string& text, SearchType type) {
  findCommonEvents(
      m_data.get(), m_common,
      [&](auto& object) {
        return object.hasStringReference(text, type);
      },
      [&](auto& command) {
        return command.hasRowReference(text, type);
      },
      -1);
  attach(m_common);
}

void ReferenceSearch::searchAllEffectsByTarget(int id, SearchType type) {
  m_effects.clear();
  auto* db = Database::instance();
  if (!db || (m_data && m_data->owner.lock().get() != db) || (type != SearchType::CommonEvent && type != SearchType::Skill && type != SearchType::State)) {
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
}

void ReferenceSearch::searchAllTraitsByTarget(int id, SearchType type) {
  m_traits.clear();
  auto* db = Database::instance();
  if (!db || (m_data && m_data->owner.lock().get() != db) || (type != SearchType::Skill && type != SearchType::State)) {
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
}
