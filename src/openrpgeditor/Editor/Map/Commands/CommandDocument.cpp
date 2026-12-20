#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include "Database/Serializable/FileQueue.hpp"
#include "Editor/Map/Commands/CommandTheme.hpp"
#include "glacier/core/String.hpp"
#include <fstream>

namespace editor {
std::string CommandTheme::operation(int code) {
  auto name = magic_enum::enum_name(static_cast<EventCode>(code));
  if (name.empty())
    return "CommandUnknown";
  std::string selector = "Command";
  while (!name.empty()) {
    if (name.starts_with("_del_")) {
      name.remove_prefix(5);
      continue;
    }
    if (name.front() != '_')
      selector += name.front();
    name.remove_prefix(1);
  }
  return selector;
}

using Json = nlohmann::ordered_json;
struct CommandDocument::State {
  std::filesystem::path data;
  std::unique_ptr<Database> db;
  std::vector<std::shared_ptr<IEventCommand>> nodes;
  std::vector<Line> lines;
};
CommandDocument::CommandDocument()
: m_state(std::make_unique<State>()) {
  ore::i18n::setTranslator([](std::string_view source) { return glacier::tr(source); });
}
CommandDocument::~CommandDocument() = default;

void CommandDocument::setProject(const std::filesystem::path& data, bool mz) {
  prepareProject(data, mz);
  if (!data.empty())
    FileQueue::instance().wait();
}

void CommandDocument::prepareProject(const std::filesystem::path& data, bool mz, const nlohmann::ordered_json* tilesetsIndex, const nlohmann::ordered_json* eventsIndex) {
  auto& s = *m_state;
  if (s.db && s.data == data && s.db->isMZ() == mz)
    return;
  s.nodes.clear();
  s.lines.clear();
  s.db.reset();
  s.data = data;
  const auto base = data.parent_path();
  const auto marker = base / (mz ? "Game.rmmzproject" : "Game.rpgproject");
  std::ifstream stream(marker);
  std::string engine;
  std::string version;
  stream >> engine >> version;
  s.db = std::make_unique<Database>(base.string(), marker.string(), version, mz, Database::Purpose::CommandFormatting);
  if (data.empty())
    return;
  auto& files = FileQueue::instance();
  files.reset();
  files.setBasepath(base.string());
  s.db->load(tilesetsIndex, eventsIndex);
}
namespace {
bool continuation(int code, int next) {
  switch (code) {
  case 101:
    return next == 401;
  case 105:
    return next == 405;
  case 108:
    return next == 408;
  case 205:
    return next == 505;
  case 302:
    return next == 605;
  case 355:
    return next == 655;
  case 357:
    return next == 657;
  default:
    return false;
  }
}
int commandCode(const Json& command) {
  const auto code = command.find("code");
  return code != command.end() && code->is_number_integer() ? code->get<int>() : -1;
}
} // namespace
void CommandDocument::load(const Json& list) {
  auto& s = *m_state;
  if (!s.db)
    setProject({}, false);
  s.nodes.clear();
  s.lines.clear();
  if (!list.is_array())
    return;
  s.lines.resize(list.size());
  // Parse once per command including its continuation records. A fold only
  // changes the visible line mapping and never reconstructs command nodes.
  for (size_t first = 0; first < list.size();) {
    const int code = commandCode(list[first]);
    size_t end = first + 1;
    while (end < list.size() && continuation(code, commandCode(list[end])))
      ++end;
    bool valid = code >= 0;
    for (size_t i = first; i < end && valid; ++i) {
      const auto& row = list[i];
      auto args = row.find("parameters");
      auto indent = row.find("indent");
      valid = args != row.end() && args->is_array() && validCommandParameters(commandCode(row), *args) && (indent == row.end() || (indent->is_number_integer() && *indent >= 0 && *indent < 256));
    }
    auto& line = s.lines[first];
    line.step = int(s.nodes.size()) + 1;
    std::shared_ptr<IEventCommand> node;
    if (valid) {
      CommandParser parser;
      auto parsed = parser.parse(Json(list.begin() + first, list.begin() + end));
      if (!parsed.empty())
        node = parsed[0];
    }
    s.nodes.push_back(node);
    std::string rep = node ? node->stringRep(*s.db, true) : glacier::tr("Invalid command");
    size_t offset = 0;
    for (size_t row = first; row < end; ++row) {
      const auto stop = rep.find('\n', offset);
      s.lines[row].runs = ColorFormatter::runs(std::string_view(rep).substr(offset, stop - offset));
      if (stop == std::string::npos)
        break;
      offset = stop + 1;
    }
    first = end;
  }
}
const CommandDocument::Line& CommandDocument::line(int index) const { return m_state->lines[index]; }
} // namespace editor
