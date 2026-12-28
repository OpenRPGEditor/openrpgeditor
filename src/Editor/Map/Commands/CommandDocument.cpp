#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/CommandRows.hpp"
#include "Database/Database.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Editor/Map/Commands/CommandTheme.hpp"
#include "glacier/core/Translation.hpp"
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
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
  CommandRows rows;
  const Json* events{};
  const Json* draft{};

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

void CommandDocument::load(const Json& list) {
  auto& state = *m_state;
  const auto& database = state.database();
  const Database::EventNameScope names(database, state.events, state.draft);
  state.rows.parse(list);
  state.lines.clear();
  state.lines.resize(state.rows.rowCount());
  for (int first = 0; first < state.rows.rowCount(); first = state.rows.at(first).last + 1) {
    state.formatGroup(database, first);
  }
}

std::vector<int> CommandDocument::refreshEventName(int id) {
  std::vector<int> changed;
  if (id <= 0 || m_state->lines.empty()) {
    return changed;
  }

  auto& state = *m_state;
  const auto& database = state.database();
  const Database::EventNameScope names(database, state.events, state.draft);
  for (int row = 0; row < state.rows.rowCount(); row = state.rows.at(row).last + 1) {
    const auto& command = state.rows.at(row);
    if (command.node == nullptr || !command.node->hasReference(id, SearchType::Event)) {
      continue;
    }

    state.formatGroup(database, row);
    for (int index = row; index <= command.last; ++index) {
      changed.push_back(index);
    }
  }

  return changed;
}

const CommandDocument::Line& CommandDocument::line(int index) const {
  return m_state->lines.at(index);
}
} // namespace editor
