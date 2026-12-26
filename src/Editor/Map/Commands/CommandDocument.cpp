#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/CommandRows.hpp"
#include "Database/Database.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Editor/Map/Commands/CommandTheme.hpp"
#include "glacier/core/Translation.hpp"
#include <cstddef>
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
};

CommandDocument::CommandDocument()
: m_state(std::make_unique<State>()) {
  ore::i18n::setTranslator(&glacier::tr);
}

CommandDocument::~CommandDocument() = default;

const CommandRows& CommandDocument::rows() const {
  return m_state->rows;
}

void CommandDocument::load(const Json& list) {
  auto& state = *m_state;
  // Standalone command previews have no open project.
  if (Database::instance() == nullptr) {
    state.empty = std::make_unique<Database>("", "", "", false, Database::Purpose::CommandFormatting);
  }
  const auto& database = *Database::instance();
  state.rows.parse(list);
  state.lines.clear();
  state.lines.resize(state.rows.rowCount());
  for (int first = 0; first < state.rows.rowCount();) {
    const int end = state.rows[first].last + 1;
    for (int row = first; row < end; ++row) {
      state.lines.at(row).step = row + 1;
    }

    const auto* node = state.rows.command(first);
    const std::string rep = node != nullptr ? node->stringRep(database, true) : glacier::tr("Invalid command");
    std::size_t offset = 0;
    for (int row = first; row < end; ++row) {
      const auto stop = rep.find('\n', offset);
      state.lines.at(row).runs = ColorFormatter::runs(std::string_view(rep).substr(offset, stop - offset));
      if (stop == std::string::npos) {
        break;
      }
      offset = stop + 1;
    }
    first = end;
  }
}

const CommandDocument::Line& CommandDocument::line(int index) const {
  return m_state->lines.at(index);
}
} // namespace editor
