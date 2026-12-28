#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/Script.hpp"
#include <cctype>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

IEventCommand::IEventCommand(const std::optional<int>& _indent)
: m_indent(_indent) {}

void IEventCommand::serialize(nlohmann::ordered_json& out, const bool doIndent, const bool doParameters, bool oldValues) const {
  if (m_extensions) {
    out = *m_extensions;
  }
  out["code"] = code();

  if (doIndent) {
    out["indent"] = indent();
  }

  if (doParameters) {
    out["parameters"] = nlohmann::ordered_json::array();
    serializeParameters(out["parameters"]);
    if (m_extensions && m_extensions->contains("parameters")) {
      for (const auto& value : m_extensions->at("parameters")) {
        out["parameters"].push_back(value);
      }
    }
  }
}

std::string IEventCommand::stringRep(const Database& db, const bool colored) const {
  return indentText(indent()) + symbol(code()) + ColorFormatter::getColorCode(code(), colored) + DecodeEnumName(code()) + ColorFormatter::popColor(colored);
}

std::string IEventCommand::symbol(EventCode code) {
  return static_cast<int>(code) < 400 ? DIAMOND.data() : COLON.data();
}

std::string IEventCommand::indentText(const std::optional<int>& indent) {
  std::string text;
  for (int i = 0; i < indent; ++i) {
    text += "  ";
  }
  return text;
}

bool IEventCommand::hasReference(int id, SearchType type) {
  CommandReference ref(type, id);
  visitReferences(ref);
  return ref.matched();
}

bool IEventCommand::setReference(int id, int replacement, SearchType type) {
  if (id == replacement) {
    return false;
  }
  CommandReference ref(type, id, replacement);
  visitReferences(ref);
  if (ref.matched()) {
    setModified();
  }
  return ref.matched();
}

bool IEventCommand::remapReferences(SearchType type, const std::unordered_map<int, int>& replacements) {
  if ((type != SearchType::Map && type != SearchType::Event) || replacements.empty()) {
    return false;
  }
  CommandReference ref(type, replacements);
  visitReferences(ref);
  if (ref.matched()) {
    setModified();
  }
  return ref.matched();
}

bool IEventCommand::hasStringReference(const std::string& text, SearchType type) {
  CommandReference ref(type, text);
  visitReferences(ref);
  return ref.matched();
}

bool IEventCommand::setStringReference(const std::string& text, const std::string& replacement, SearchType type) {
  if (text.empty() || text == replacement) {
    return false;
  }
  // Callers can pass a field of this command as the search key.
  const auto needle = text;
  const auto value = replacement;
  CommandReference ref(type, needle, &value);
  visitReferences(ref);
  if (ref.matched()) {
    setModified();
  }
  return ref.matched();
}

void CommandReference::field(SearchType type, int& value) {
  if (m_text || type != m_type || value == 0) {
    return;
  }
  // Character -1 is the player and 0 is this event. Neither denotes a database ID.
  if ((type == SearchType::Map || type == SearchType::Event) && (value < 0 || (m_newId && *m_newId <= 0))) {
    return;
  }
  if (m_replacements) {
    const auto it = m_replacements->find(value);
    if (it == m_replacements->end() || it->second <= 0 || it->second == value) {
      return;
    }
    value = it->second;
  } else {
    if (value != m_id) {
      return;
    }
    if (m_newId) {
      value = *m_newId;
    }
  }
  m_found = true;
}

void CommandReference::destination(TransferMode mode, int& map, int& x, int& y) {
  if (mode == TransferMode::Direct) {
    field(SearchType::Map, map);
  } else if (mode == TransferMode::Variable_Designation) {
    field(SearchType::Variable, map);
    field(SearchType::Variable, x);
    field(SearchType::Variable, y);
  }
}

void CommandReference::range(SearchType type, int& first, int& last) {
  if (m_text || m_id == 0 || m_id < first || m_id > last) {
    return;
  }
  if (first == last) {
    field(type, first);
    field(type, last);
  } else if (!m_newId && (m_type == type || m_type == SearchType::Range)) {
    m_found = true;
  }
}

void CommandReference::child(IEventCommand& command) {
  if (m_replacements) {
    m_found |= command.remapReferences(m_type, *m_replacements);
  } else if (m_text) {
    m_found |= m_newText ? command.setStringReference(*m_text, *m_newText, m_type) : command.hasStringReference(*m_text, m_type);
  } else {
    m_found |= m_newId ? command.setReference(m_id, *m_newId, m_type) : command.hasReference(m_id, m_type);
  }
}

void CommandReference::goods(ShopType type, int& id) {
  switch (type) {
  case ShopType::Item:
    field(SearchType::Items, id);
    break;
  case ShopType::Weapon:
    field(SearchType::Weapons, id);
    break;
  case ShopType::Armor:
    field(SearchType::Armors, id);
    break;
  }
}

void CommandReference::text(std::string& value, SearchType type) {
  if (!m_text || type != m_type) {
    return;
  }
  auto pos = value.find(*m_text);
  if (pos == std::string::npos) {
    return;
  }
  if (!m_newText) {
    m_found = true;
    return;
  }
  if (m_text->empty() || *m_newText == *m_text) {
    return;
  }
  m_found = true;
  do {
    value.replace(pos, m_text->size(), *m_newText);
    pos = value.find(*m_text, pos + m_newText->size());
  } while (pos != std::string::npos);
}

void CommandReference::audio(Audio& audio) {
  if (!m_text || m_type != SearchType::Audio || audio.name().empty()) {
    return;
  }
  auto name = audio.name();
  text(name, SearchType::Audio);
  if (name != audio.name()) {
    audio.setName(name);
  }
}

// Message windows expand \V[n] and \N[n]. A doubled slash is literal.
void CommandReference::message(std::string& value) {
  if (m_text) {
    text(value);
    return;
  }
  if ((m_type != SearchType::Variable && m_type != SearchType::Actor) || m_id == 0) {
    return;
  }
  const char escape = m_type == SearchType::Variable ? 'V' : 'N';
  const auto operand = "[" + std::to_string(m_id) + "]";
  for (size_t i = 0; i + 1 < value.size();) {
    if (value[i++] != '\\') {
      continue;
    }
    const auto code = static_cast<unsigned char>(value[i++]);
    if (std::toupper(code) != escape || !std::string_view(value).substr(i).starts_with(operand)) {
      continue;
    }
    m_found = true;
    if (!m_newId) {
      return;
    }
    const auto replacement = "[" + std::to_string(*m_newId) + "]";
    value.replace(i, operand.size(), replacement);
    i += replacement.size();
  }
}

namespace {
size_t skipScriptSpacing(std::string_view source, size_t offset) {
  while (offset < source.size()) {
    offset = source.find_first_not_of(" \t\n\r\f\v", offset);
    if (offset == std::string_view::npos) {
      return source.size();
    }

    const auto rest = source.substr(offset);
    if (rest.starts_with("//")) {
      offset = source.find_first_of("\r\n", offset + 2);
    } else if (rest.starts_with("/*")) {
      const auto end = source.find("*/", offset + 2);
      if (end == std::string_view::npos) {
        return source.size();
      }

      offset = end + 2;
    } else {
      return offset;
    }
  }

  return source.size();
}

bool consumeScriptToken(std::string_view source, size_t& offset, std::string_view token) {
  const auto start = skipScriptSpacing(source, offset);
  if (!source.substr(start).starts_with(token)) {
    return false;
  }

  offset = start + token.size();
  return true;
}

struct ScriptId {
  size_t start;
  size_t length;
};

std::vector<ScriptId> scriptIds(const std::string& script, SearchType type, int id, bool firstOnly) {
  std::vector<ScriptId> hits;
  const bool variable = type == SearchType::Variable;
  const std::string_view object = variable ? "$gameVariables" : "$gameSwitches";
  const auto number = std::to_string(id);
  std::string alias;

  if (auto* db = Database::instance(); db != nullptr && db->gameConstants) {
    const auto& ids = variable ? db->gameConstants->variables : db->gameConstants->switches;
    if (const auto it = ids.find(id); it != ids.end() && !it->second.empty()) {
      alias = (variable ? "VAR_" : "SW_") + it->second;
    }
  }

  // Only remap direct arguments. Expressions and computed IDs need review.
  bool member = false;
  for (size_t i = 0; i < script.size();) {
    i = skipScriptSpacing(script, i);
    if (i == script.size()) {
      break;
    }

    const char character = script.at(i);
    const bool qualified = member;
    member = character == '.';

    if (character == '"' || character == '\'' || character == '`') {
      ++i;
      while (i < script.size() && script.at(i) != character) {
        if (script.at(i) == '\\') {
          ++i;
        }

        ++i;
      }

      ++i;
      continue;
    }

    if (character != '$' || qualified || !std::string_view(script).substr(i).starts_with(object)) {
      ++i;
      continue;
    }

    const auto previous = i == 0 ? ' ' : script.at(i - 1);
    if (std::isalnum(static_cast<unsigned char>(previous)) != 0 || previous == '_' || previous == '$') {
      ++i;
      continue;
    }

    i += object.size();
    auto cursor = i;
    if (!consumeScriptToken(script, cursor, ".")) {
      continue;
    }

    const bool write = consumeScriptToken(script, cursor, "setValue");
    if ((!write && !consumeScriptToken(script, cursor, "value")) || !consumeScriptToken(script, cursor, "(")) {
      continue;
    }

    const auto start = skipScriptSpacing(script, cursor);
    if (!consumeScriptToken(script, cursor, number) && (alias.empty() || !consumeScriptToken(script, cursor, alias))) {
      continue;
    }

    const auto end = cursor;
    if (!consumeScriptToken(script, cursor, write ? "," : ")")) {
      continue;
    }

    hits.push_back({.start = start, .length = end - start});
    if (firstOnly) {
      break;
    }

    i = end;
  }

  return hits;
}
} // namespace

void CommandReference::script(std::string& script) {
  if (m_text != nullptr) {
    text(script, SearchType::Script);
    return;
  }

  if ((m_type != SearchType::Variable && m_type != SearchType::Switch) || m_id == 0) {
    return;
  }

  const auto hits = scriptIds(script, m_type, m_id, !m_newId);
  m_found |= !hits.empty();
  if (m_newId && !hits.empty()) {
    const auto replacement = std::to_string(*m_newId);
    for (const auto& hit : std::views::reverse(hits)) {
      script.replace(hit.start, hit.length, replacement);
    }
  }
}

void CommandReference::script(ScriptCommand& command, std::vector<bool>* rows) {
  if (m_text != nullptr) {
    script(command.script);
    children(command.moreScript);
    return;
  }

  if ((m_type != SearchType::Variable && m_type != SearchType::Switch) || m_id == 0) {
    return;
  }

  if (command.moreScript.empty()) {
    script(command.script);
    if (rows != nullptr) {
      rows->assign(1, m_found);
    }

    return;
  }

  // MV and MZ join the rows before evaluation. Keep the offsets of real rows,
  // including empty ones, so a hit belongs to the row containing the ID.
  struct Row {
    size_t start;
    NextScriptCommand* child;
  };

  std::string source = command.script;
  std::vector<Row> lines{{.start = 0, .child = nullptr}};
  for (const auto& child : command.moreScript) {
    if (child) {
      source += '\n';
      lines.push_back({.start = source.size(), .child = child.get()});
      source += child->script;
    }
  }

  if (rows != nullptr) {
    rows->assign(lines.size(), false);
  }

  const auto hits = scriptIds(source, m_type, m_id, rows == nullptr && !m_newId);
  auto hit = hits.rbegin();
  const auto replacement = m_newId ? std::to_string(*m_newId) : std::string{};

  // Work backwards so a wider or narrower replacement cannot shift earlier IDs.
  for (size_t count = lines.size(); count > 0 && hit != hits.rend(); --count) {
    const auto index = count - 1;
    const auto& row = lines.at(index);
    if (hit->start < row.start) {
      continue;
    }

    if (m_rowOnly && index != 0) {
      return;
    }

    m_found = true;
    if (rows != nullptr) {
      rows->at(index) = true;
    }

    auto& value = row.child == nullptr ? command.script : row.child->script;
    while (hit != hits.rend() && hit->start >= row.start) {
      if (m_newId) {
        value.replace(hit->start - row.start, hit->length, replacement);
      }

      ++hit;
    }

    if (m_newId && row.child != nullptr) {
      row.child->setModified();
    }
  }
}

void CommandReference::equipment(int actor, int slot, int& id) {
  if (m_type == SearchType::Equipment) {
    field(m_type, id);
    return;
  }
  if (m_type != SearchType::Weapons && m_type != SearchType::Armors) {
    return;
  }

  const auto* db = Database::instance();
  const int type = db != nullptr && slot > 0 ? db->slotIdToEquipId(actor, slot - 1) : slot;
  field(type <= 1 ? SearchType::Weapons : SearchType::Armors, id);
}
