#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/CommandRows.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseGeneration.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/RecordNameChange.hpp"
#include "Database/TroopNameScope.hpp"
#include "Editor/Map/Commands/CommandTheme.hpp"
#include "glacier/core/Translation.hpp"
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
std::string CommandTheme::operation(int code) {
  const auto name = EnumIdentifier(static_cast<EventCode>(code));
  return name.empty() ? "CommandUnknown" : "Command" + name;
}

using Json = nlohmann::ordered_json;

struct CommandDocument::State {
  std::unique_ptr<Database> empty;
  std::vector<Line> lines;
  std::vector<std::string> members;
  CommandRows rows;
  const Json* events{};
  const Json* draft{};
  rpgm::DatabaseGeneration generation;
  std::function<void(int)> update;

  State() {
    rpgm::recordNameChanged().connect<&State::refresh>(this);
  }

  ~State() {
    rpgm::recordNameChanged().disconnect<&State::refresh>(this);
  }

  void refresh(std::optional<rpgm::RecordNameChange> change) {
    const auto* db = Database::instance();
    if (db == nullptr || !generation.current() || lines.empty()) {
      return;
    }

    const rpgm::TroopNameScope troop(*db, members);
    const Database::EventNameScope names(*db, events, draft);
    for (int row = 0; row < rows.rowCount(); row = rows.at(row).last + 1) {
      const auto& command = rows.at(row);
      if (command.node == nullptr || (change && !command.node->hasReference(change->id, change->type))) {
        continue;
      }

      formatGroup(*db, row);
      if (update) {
        for (int index = row; index <= command.last; ++index) {
          update(index);
        }
      }
    }
  }

  const Database& database() {
    // Standalone command previews have no open project.
    if (Database::instance() == nullptr) {
      empty = std::make_unique<Database>("", "", "", false, Database::Purpose::CommandFormatting);
    }

    return *Database::instance();
  }

  void formatGroup(const Database& db, int first) {
    const auto* node = rows.command(first);
    const auto text = node != nullptr ? node->stringRep(db, true) : glacier::tr("Invalid command");
    std::string_view remaining(text);
    for (int row = first; row <= rows.at(first).last; ++row) {
      const auto stop = remaining.find('\n');
      auto& line = lines.at(row);
      line.step = row + 1;
      line.runs = ColorFormatter::runs(remaining.substr(0, stop));
      remaining = stop == std::string_view::npos ? std::string_view{} : remaining.substr(stop + 1);
    }
  }
};

CommandDocument::CommandDocument()
: m_state(std::make_unique<State>()) {}

CommandDocument::~CommandDocument() = default;

const CommandRows& CommandDocument::rows() const {
  return m_state->rows;
}

void CommandDocument::setEventContext(const Json* events, const Json& draft) {
  m_state->events = events;
  m_state->draft = &draft;
}

void CommandDocument::setTroopMembers(std::vector<std::string> names) {
  if (m_state->members != names) {
    m_state->members = std::move(names);
    m_state->refresh(std::nullopt);
  }
}

void CommandDocument::load(const Json& list) {
  auto& state = *m_state;
  const auto& database = state.database();
  const rpgm::TroopNameScope troop(database, state.members);
  const Database::EventNameScope names(database, state.events, state.draft);
  state.generation = rpgm::DatabaseGeneration{};
  state.rows.parse(list);
  state.lines.clear();
  state.lines.resize(state.rows.rowCount());
  for (int first = 0; first < state.rows.rowCount(); first = state.rows.at(first).last + 1) {
    state.formatGroup(database, first);
  }
}

void CommandDocument::refreshEventName(int id) {
  if (id > 0) {
    m_state->refresh(rpgm::RecordNameChange{.type = SearchType::Event, .id = id});
  }
}

void CommandDocument::onLineChanged(std::function<void(int)> update) {
  m_state->update = std::move(update);
}

const CommandDocument::Line& CommandDocument::line(int index) const {
  return m_state->lines.at(index);
}
} // namespace editor
