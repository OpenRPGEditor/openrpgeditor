#include "Database/CommandSequence.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/EventCode.hpp"

#include "Database/CommandContinuations.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/EventCommands/ScrollingText.hpp"
#include "Database/EventCommands/ShowText.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rpgm {

int CommandSequence::movementStep(int row) const {
  if (code(row) != magic_enum::enum_integer(EventCode::Movement_Route_Step)) {
    return -1;
  }

  const auto group = block(row);
  if (group.first < 0) {
    return -1;
  }

  const auto* steps = continuations::payload(m_list.at(group.first));
  std::vector<int> records;
  std::vector<int> blanks;
  if (steps == nullptr || !continuations::collectRouteRows(m_list, group.first, group.last, *steps, records, blanks)) {
    return -1;
  }

  const auto found = std::ranges::lower_bound(records, row);
  return found != records.end() && *found == row ? static_cast<int>(found - records.begin()) : -1;
}

CommandSequence::Range CommandSequence::block(int row) const {
  const int level = indent(row);
  if (level < 0 || code(row) <= magic_enum::enum_integer(EventCode::Event_Dummy)) {
    return {};
  }

  int first = row;
  if (const int owner = CommandRows::parentCode(code(row)); owner >= 0) {
    while (first > 0 && code(first) == code(row)) {
      --first;
    }

    if (code(first) != owner) {
      return {};
    }
  } else if (const int opener = parent(code(row)); opener > magic_enum::enum_integer(EventCode::Event_Dummy)) {
    while (first > 0 && indent(first - 1) >= level) {
      --first;
      if (indent(first) != level) {
        continue;
      }

      if (code(first) == opener) {
        break;
      }

      if (parent(code(first)) != opener || code(first) == endCode(opener)) {
        return {};
      }
    }

    if (code(first) != opener || indent(first) != level) {
      return {};
    }
  }

  const int head = code(first);
  const int end = endCode(head);
  int last = first;
  if (end != magic_enum::enum_integer(EventCode::Event_Dummy) && (head != magic_enum::enum_integer(EventCode::Battle_Processing) || code(first + 1) == magic_enum::enum_integer(EventCode::If_Win))) {
    while (++last < size()) {
      if (indent(last) > level) {
        continue;
      }

      if (indent(last) != level || parent(code(last)) != head) {
        return {};
      }

      if (code(last) == end) {
        return {first, last};
      }
    }

    return {};
  }

  while (last + 1 < size() && CommandRows::parentCode(code(last + 1)) == head) {
    ++last;
  }

  return {first, last};
}

bool CommandSequence::generated(int row) const {
  return endCode(parent(code(row))) != magic_enum::enum_integer(EventCode::Event_Dummy);
}

bool CommandSequence::insertionPoint(int row) const {
  return code(row) == magic_enum::enum_integer(EventCode::Event_Dummy);
}

CommandSequence::Range CommandSequence::allCommands() const {
  int last = size() - 1;
  if (insertionPoint(last) && indent(last) == 0) {
    --last;
  }

  return last >= 0 ? Range{0, last} : Range{};
}

int CommandSequence::elseRow(int row) const {
  if (code(row) != magic_enum::enum_integer(EventCode::Conditional_Branch)) {
    return -1;
  }

  const auto span = block(row);
  for (int i = row + 1; i < span.last; ++i) {
    if (code(i) == magic_enum::enum_integer(EventCode::Else) && indent(i) == indent(row)) {
      return i;
    }
  }

  return -1;
}

bool CommandSequence::setElseBranch(int row, bool enabled) {
  const auto span = block(row);
  if (span.first != row || code(row) != magic_enum::enum_integer(EventCode::Conditional_Branch) || span.last <= row || indent(row) == std::numeric_limits<int>::max()) {
    return false;
  }

  const int marker = elseRow(row);
  if (enabled && marker < 0) {
    const int level = indent(row);
    m_list.insert(m_list.begin() + span.last, {make(magic_enum::enum_integer(EventCode::Else), level), make(magic_enum::enum_integer(EventCode::Event_Dummy), level + 1)});
  } else if (!enabled && marker >= 0) {
    m_list.erase(m_list.begin() + marker, m_list.begin() + span.last);
  }

  return true;
}

CommandSequence::Range CommandSequence::arm(int row) const {
  const auto whole = block(row);
  if (whole.first < 0) {
    return row >= 0 && row < size() ? Range{row, row} : Range{};
  }

  if (whole.first == whole.last || !endCode(code(whole.first))) {
    return whole;
  }

  int start = row;
  if (row == whole.last) {
    do {
      --start;
    } while (start > whole.first && indent(start) > indent(row));
  }

  if (start == whole.first && (code(start) == magic_enum::enum_integer(EventCode::Show_Choices) || code(start) == magic_enum::enum_integer(EventCode::Battle_Processing))) {
    return whole;
  }

  int next = start + 1;
  while (next < whole.last && indent(next) > indent(start)) {
    ++next;
  }

  return {start, next == whole.last ? next : next - 1};
}

CommandSequence::Range CommandSequence::editable(Range range) const {
  if (range.first < 0 || range.last >= size() || range.first > range.last) {
    return {};
  }

  const auto outer = block(range.first);
  if (outer.first >= 0 && outer.last >= range.last && (outer.first < range.first || outer.last > range.last)) {
    if (arm(range.first).last != range.last) {
      return {};
    }

    ++range.first;
    if (range.last == outer.last) {
      --range.last;
    }
  }

  if (insertionPoint(range.last)) {
    --range.last;
  }

  if (range.first > range.last) {
    return {};
  }

  for (int i = range.first; i <= range.last;) {
    const auto span = block(i);
    if (span.first != i || span.last > range.last || indent(i) != indent(range.first)) {
      return {};
    }

    i = span.last + 1;
  }

  return range;
}

CommandSequence::Json CommandSequence::copy(Range selection) const {
  const auto span = editable(selection);
  if (span.first < 0) {
    return Json::array();
  }

  return Json(m_list.begin() + span.first, m_list.begin() + span.last + 1);
}

bool CommandSequence::erase(Range selection) {
  const auto span = editable(selection);
  if (span.first < 0) {
    return false;
  }

  m_list.erase(m_list.begin() + span.first, m_list.begin() + span.last + 1);
  terminate();
  return true;
}

CommandSequence::Json CommandSequence::copy(int row) const {
  return copy(block(row));
}

bool CommandSequence::erase(int row) {
  return erase(block(row));
}

int CommandSequence::move(int row, int before) {
  return move(block(row), before);
}

int CommandSequence::move(Range selection, int before) {
  const auto range = editable(selection);
  const int target = destination(before);
  if (range.first < 0 || target < 0 || (target >= range.first && target <= range.last)) {
    return -1;
  }

  Json commands(m_list.begin() + range.first, m_list.begin() + range.last + 1);
  if (!reindent(commands, target)) {
    return -1;
  }

  const int index = target > range.last ? target - (range.last - range.first + 1) : target;
  m_list.erase(m_list.begin() + range.first, m_list.begin() + range.last + 1);
  return splice(index, commands);
}

int CommandSequence::insert(int before, const Json& commands) {
  const int target = destination(before);
  if (target < 0) {
    return -1;
  }

  auto rows = commands.is_array() ? commands : expand(commands);
  if (!rows.is_array() || rows.empty()) {
    return -1;
  }

  if (!commands.is_array() &&
      (CommandRows::codeOf(commands) == magic_enum::enum_integer(EventCode::Next_Text) || CommandRows::codeOf(commands) == magic_enum::enum_integer(EventCode::Next_Scrolling_Text))) {
    const int head = parent(CommandRows::codeOf(commands));
    if (before > 0 && (code(before - 1) == head || code(before - 1) == CommandRows::codeOf(commands)) && indent(before - 1) == indent(before)) {
      if (!reindent(rows, before)) {
        return -1;
      }

      return splice(before, rows);
    }

    auto parameters = Json::array();
    if (head == magic_enum::enum_integer(EventCode::Show_Text)) {
      ShowTextCommand{}.serializeParameters(parameters);
    } else {
      ShowScrollTextCommand{}.serializeParameters(parameters);
    }

    rows.insert(rows.begin(), make(head, CommandRows::levelOf(commands), std::move(parameters)));
  }

  if (!reindent(rows, target)) {
    return -1;
  }

  CommandSequence check(rows);
  for (int i = 0; i < check.size();) {
    auto range = check.block(i);
    if (range.first != i || check.indent(i) != check.indent(0)) {
      return -1;
    }

    i = range.last + 1;
  }

  return splice(target, rows);
}

CommandSequence::Json CommandSequence::expand(const Json& command) {
  const int type = CommandRows::codeOf(command);
  const int depth = CommandRows::levelOf(command);
  if (type <= magic_enum::enum_integer(EventCode::Event_Dummy) || depth < 0 || depth == std::numeric_limits<int>::max()) {
    return Json::array();
  }

  Json rows = Json::array({command});
  if (!command.contains("parameters")) {
    rows.front()["parameters"] = Json::array();
  }

  const auto args = rows.front()["parameters"];
  if (!args.is_array()) {
    return Json::array();
  }

  if (continuations::supports(type)) {
    return continuations::expand(rows.front());
  }

  constexpr auto dummy = magic_enum::enum_integer(EventCode::Event_Dummy);
  auto add = [&](int code, Json parameters = Json::array()) {
    rows.push_back(make(code, depth + (code == dummy), std::move(parameters)));
  };

  const auto operation = static_cast<EventCode>(type);
  const auto continuation = CommandPairs::continuation(operation).value_or(operation);
  switch (operation) {
  case EventCode::Show_Text:
  case EventCode::Show_Scrolling_Text:
    add(magic_enum::enum_integer(continuation), {""});
    break;
  case EventCode::Conditional_Branch:
  case EventCode::Loop:
    add(dummy);
    add(endCode(type));
    break;
  case EventCode::Show_Choices: {
    if (args.empty() || !args[0].is_array() || args[0].empty()) {
      return Json::array();
    }

    int i = 0;
    for (const auto& label : args[0]) {
      if (!label.is_string()) {
        return Json::array();
      }

      add(magic_enum::enum_integer(EventCode::When_Selected), {i++, label});
      add(dummy);
    }

    constexpr int cancelBranch = -2;
    if (args.size() > 1 && args.at(1) == cancelBranch) {
      add(magic_enum::enum_integer(EventCode::When_Cancel));
      add(dummy);
    }

    add(endCode(type));
    break;
  }

  case EventCode::Battle_Processing: {
    const bool escape = args.size() > 2 && args[2] == true;
    const bool lose = args.size() > 3 && args[3] == true;
    if (escape || lose) {
      add(magic_enum::enum_integer(EventCode::If_Win));
      add(dummy);
      if (escape) {
        add(magic_enum::enum_integer(EventCode::If_Escape));
        add(dummy);
      }

      if (lose) {
        add(magic_enum::enum_integer(EventCode::If_Lose));
        add(dummy);
      }

      add(endCode(type));
    }

    break;
  }

  case EventCode::Next_Text:
  case EventCode::Next_Scrolling_Text:
  case EventCode::Comment:
  case EventCode::Script: {
    if (args.empty() || !args[0].is_string()) {
      return Json::array();
    }

    const auto& text = args[0].get_ref<const std::string&>();
    std::size_t start = 0;
    for (;;) {
      const auto next = text.find('\n', start);
      auto line = text.substr(start, next - start);
      if (next != std::string::npos && !line.empty() && line.back() == '\r') {
        line.pop_back();
      }

      if (!start) {
        rows[0]["parameters"][0] = line;
      } else {
        add(magic_enum::enum_integer(continuation), {line});
      }

      if (next == std::string::npos) {
        break;
      }

      start = next + 1;
    }

    break;
  }

  default:
    break;
  }

  return rows;
}

CommandSequence::Json CommandSequence::merged(int row) const {
  const auto span = block(row);
  if (span.first >= 0 && continuations::supports(code(span.first))) {
    return continuations::merged(m_list, span.first, row);
  }

  const auto range = lines(row);
  if (range.first < 0) {
    return nullptr;
  }

  Json result = m_list[range.first];
  if (range.first == range.last) {
    return result;
  }

  std::string value;
  for (int i = range.first; i <= range.last; ++i) {
    const auto args = m_list[i].find("parameters");
    if (args == m_list[i].end() || !args->is_array() || args->empty() || !args->front().is_string()) {
      return nullptr;
    }

    if (i != range.first) {
      value += '\n';
    }

    value += args->front().get_ref<const std::string&>();
  }

  result["parameters"][0] = std::move(value);
  return result;
}

std::optional<std::string> CommandSequence::messageText(int row) const {
  if (code(row) != magic_enum::enum_integer(EventCode::Show_Text) && code(row) != magic_enum::enum_integer(EventCode::Show_Scrolling_Text)) {
    return std::nullopt;
  }

  const auto span = block(row);
  if (span.first != row) {
    return std::nullopt;
  }

  std::string text;
  for (int i = row + 1; i <= span.last; ++i) {
    const auto* args = continuations::parameters(m_list[i]);
    if (!args || args->empty() || !args->front().is_string()) {
      return std::nullopt;
    }

    if (i != row + 1) {
      text += '\n';
    }

    text += args->front().get_ref<const std::string&>();
  }

  return text;
}

int CommandSequence::setMessage(int row, const Json& header, std::string_view text, bool inserting, bool batch) {
  const int type = CommandRows::codeOf(header);
  if ((type != magic_enum::enum_integer(EventCode::Show_Text) && type != magic_enum::enum_integer(EventCode::Show_Scrolling_Text)) || continuations::parameters(header) == nullptr) {
    return -1;
  }

  Range previous;
  if (!inserting) {
    const auto original = messageText(row);
    if (!original) {
      return -1;
    }

    if (code(row) == type && (!batch || type == magic_enum::enum_integer(EventCode::Show_Scrolling_Text)) && *original == text) {
      return replace(row, header);
    }

    previous = block(row);
  }

  const int depth = inserting ? 0 : indent(row);
  const auto continuation = CommandPairs::continuation(static_cast<EventCode>(type));
  if (!continuation) {
    return -1;
  }

  constexpr std::size_t linesPerMessage = 4;
  auto lines = expand(make(magic_enum::enum_integer(*continuation), depth, {std::string(text)}));
  if (lines.empty() || (type == magic_enum::enum_integer(EventCode::Show_Text) && !batch && lines.size() > linesPerMessage)) {
    return -1;
  }

  auto first = inserting ? header : m_list[row];
  first.update(header);
  first["indent"] = depth;
  Json rows = Json::array({first});
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (type == magic_enum::enum_integer(EventCode::Show_Text) && i != 0 && i % linesPerMessage == 0) {
      rows.push_back(make(magic_enum::enum_integer(EventCode::Show_Text), depth, first.at("parameters")));
    }

    if (!inserting && i < size_t(previous.last - row)) {
      auto existing = m_list[row + 1 + i];
      if (code(row) != type) {
        existing.at("code") = magic_enum::enum_integer(*continuation);
      }

      existing.at("parameters").front() = std::move(lines.at(i).at("parameters").front());
      rows.push_back(std::move(existing));
    } else {
      rows.push_back(std::move(lines[i]));
    }
  }

  if (inserting) {
    return insert(row, rows);
  }

  m_list.erase(m_list.begin() + row, m_list.begin() + previous.last + 1);
  return splice(row, rows);
}

std::optional<CommandSequence::Target> CommandSequence::prepare(int row, bool insert) const {
  if (row == 0 && size() == 0) {
    return Target{};
  }

  const int type = code(row);
  if (type < 0) {
    return std::nullopt;
  }

  if (insert || insertionPoint(row)) {
    return Target{};
  }

  if (generated(row)) {
    return std::nullopt;
  }

  Target target{.command = merged(row)};
  if (!target.command.is_object() || target.command.empty()) {
    return std::nullopt;
  }

  if (type == magic_enum::enum_integer(EventCode::Show_Text) || type == magic_enum::enum_integer(EventCode::Show_Scrolling_Text)) {
    auto text = messageText(row);
    if (!text) {
      return std::nullopt;
    }

    target.dialogue = std::move(*text);
  }

  target.hasElse = elseRow(row) >= 0;
  return target;
}

int CommandSequence::apply(int row, const Json& command, Edit edit) {
  using enum EventCode;
  const int type = CommandRows::codeOf(command);
  const bool conditional = type == magic_enum::enum_integer(Conditional_Branch);
  if (edit.inserting && !conditional) {
    if (edit.message && command.is_object()) {
      return setMessage(row, command, *edit.message, true, edit.batch);
    }

    return insert(row, command);
  }

  const auto previous = block(row);
  if (!edit.inserting) {
    if (previous.first < 0 || generated(row)) {
      return -1;
    }

    const int original = code(row);
    if (edit.message && (original == magic_enum::enum_integer(Show_Text) || original == magic_enum::enum_integer(Show_Scrolling_Text))) {
      return setMessage(row, command, *edit.message, false, edit.batch);
    }

    if (original == type || code(previous.first) == type) {
      if (edit.movement != nullptr && type == magic_enum::enum_integer(EventCode::Set_Movement_Route)) {
        return continuations::replace(m_list, previous.first, previous.last, row, command, edit.movement);
      }

      if (!conditional) {
        return replace(row, command);
      }

      const int marker = elseRow(row);
      if (!edit.withElse && marker >= 0 && (previous.last != marker + 2 || !insertionPoint(marker + 1))) {
        return -1;
      }

      if (!setElseBranch(row, edit.withElse)) {
        return -1;
      }

      return replace(row, command);
    }

    if (previous.first != row || type <= magic_enum::enum_integer(EventCode::Event_Dummy) || parent(type) >= 0) {
      return -1;
    }

    // A type change can discard generated rows, never a branch's contents.
    for (int child = row + 1; child <= previous.last; ++child) {
      if (parent(code(child)) != original && !insertionPoint(child)) {
        return -1;
      }
    }
  }

  // Build and validate the replacement without copying the rest of the event.
  Json rows = Json::array();
  CommandSequence staged(rows);
  const int start = edit.message ? staged.setMessage(0, command, *edit.message, true, edit.batch) : staged.insert(0, command);
  if (start != 0 || (conditional && !staged.setElseBranch(start, edit.withElse))) {
    return -1;
  }

  rows.erase(rows.end() - 1);
  if (edit.inserting) {
    return insert(row, rows);
  }

  if (!reindent(rows, row)) {
    return -1;
  }

  m_list.erase(m_list.begin() + row, m_list.begin() + previous.last + 1);
  return splice(row, rows);
}

int CommandSequence::replace(int row, const Json& command) {
  const auto span = block(row);
  if (span.first >= 0 && continuations::supports(code(span.first))) {
    return continuations::replace(m_list, span.first, span.last, row, command);
  }

  const auto range = lines(row);
  if (range.first < 0 || CommandRows::codeOf(command) != code(range.first)) {
    return -1;
  }

  auto edited = m_list[range.first];
  edited.update(command);
  edited["indent"] = indent(range.first);
  const int type = CommandRows::codeOf(edited);
  if (type == magic_enum::enum_integer(EventCode::Show_Choices) || type == magic_enum::enum_integer(EventCode::Battle_Processing)) {
    return replaceBranches(range.first, edited);
  }

  if (type == magic_enum::enum_integer(EventCode::Comment) || type == magic_enum::enum_integer(EventCode::Script) || type == magic_enum::enum_integer(EventCode::Next_Text) ||
      type == magic_enum::enum_integer(EventCode::Next_Scrolling_Text)) {
    auto rows = expand(edited);
    if (rows.empty()) {
      return -1;
    }

    for (int i = 1; i < int(rows.size()) && range.first + i <= range.last; ++i) {
      auto line = m_list[range.first + i];
      if (!line.contains("parameters") || !line["parameters"].is_array()) {
        return -1;
      }

      line["parameters"][0] = rows[i]["parameters"][0];
      rows[i] = std::move(line);
    }

    m_list.erase(m_list.begin() + range.first, m_list.begin() + range.last + 1);
    return splice(range.first, rows);
  }

  m_list[range.first] = std::move(edited);
  return range.first;
}

int CommandSequence::replaceBranches(int row, const Json& command) {
  const auto range = block(row);
  const auto skeleton = expand(command);
  if (skeleton.empty()) {
    return -1;
  }

  std::map<std::pair<int, int>, Range> bodies;
  for (int i = row + 1; i < range.last;) {
    const int start = i++;
    while (i < range.last && indent(i) > indent(row)) {
      ++i;
    }

    const int type = code(start);
    int slot = 0;
    if (type == magic_enum::enum_integer(EventCode::When_Selected)) {
      const auto* args = continuations::parameters(m_list.at(start));
      if (args == nullptr || !validCommandParameters(type, *args) || args->front() < 0) {
        return -1;
      }

      slot = args->front().get<int>();
    }

    if (!bodies.emplace(std::pair{type, slot}, Range{.first = start, .last = i - 1}).second) {
      return -1;
    }
  }

  auto result = Json::array({skeleton.front()});

  for (std::size_t i = 1; i + 1 < skeleton.size(); i += 2) {
    const int type = CommandRows::codeOf(skeleton.at(i));
    const bool choice = type == magic_enum::enum_integer(EventCode::When_Selected);
    const int slot = choice ? skeleton.at(i).at("parameters").front().get<int>() : 0;
    const auto branch = bodies.find({type, slot});
    if (branch == bodies.end()) {
      result.push_back(skeleton.at(i));
      result.push_back(skeleton.at(i + 1));
      continue;
    }

    const auto [start, last] = branch->second;
    auto header = m_list.at(start);
    if (choice) {
      header.at("parameters").at(1) = skeleton.at(i).at("parameters").at(1);
    }

    result.push_back(std::move(header));
    result.insert(result.end(), m_list.begin() + start + 1, m_list.begin() + last + 1);
    bodies.erase(branch);
  }

  for (const auto& entry : bodies) {
    const auto [start, last] = entry.second;
    if (last != start + 1 || !insertionPoint(last)) {
      return -1;
    }
  }

  if (skeleton.size() > 1) {
    result.push_back(range.last == row ? skeleton.back() : m_list.at(range.last));
  }

  m_list.erase(m_list.begin() + row, m_list.begin() + range.last + 1);
  return splice(row, result);
}

int CommandSequence::size() const {
  return m_list.is_array() ? int(m_list.size()) : -1;
}

int CommandSequence::code(int row) const {
  return row >= 0 && row < size() ? CommandRows::codeOf(m_list.at(row)) : -1;
}

int CommandSequence::indent(int row) const {
  return row >= 0 && row < size() ? CommandRows::levelOf(m_list.at(row)) : -1;
}

CommandSequence::Json CommandSequence::make(int code, int indent, Json parameters) {
  return {{"code", code}, {"indent", indent}, {"parameters", std::move(parameters)}};
}

int CommandSequence::endCode(int code) {
  if (code < 0) {
    return magic_enum::enum_integer(EventCode::Event_Dummy);
  }

  const auto end = CommandPairs::end(static_cast<EventCode>(code));
  return end ? magic_enum::enum_integer(*end) : magic_enum::enum_integer(EventCode::Event_Dummy);
}

int CommandSequence::parent(int code) {
  if (code < 0) {
    return -1;
  }

  const auto pair = CommandPairs::lookup(static_cast<EventCode>(code));
  return pair ? magic_enum::enum_integer(pair->parent) : -1;
}

CommandSequence::Range CommandSequence::lines(int row) const {
  auto range = block(row);
  if (range.first < 0) {
    return {};
  }

  const int head = code(range.first);
  if (head == magic_enum::enum_integer(EventCode::Comment) || head == magic_enum::enum_integer(EventCode::Script)) {
    return range;
  }

  if ((head == magic_enum::enum_integer(EventCode::Show_Text) || head == magic_enum::enum_integer(EventCode::Show_Scrolling_Text)) && row > range.first) {
    return {range.first + 1, range.last};
  }

  return {row, row};
}

int CommandSequence::destination(int before) const {
  if (before < 0 || before > size()) {
    return -1;
  }

  if (before == size()) {
    return before > 0 && insertionPoint(before - 1) && indent(before - 1) == 0 ? before - 1 : before;
  }

  return parent(code(before)) > magic_enum::enum_integer(EventCode::Event_Dummy) ? block(before).first : before;
}

bool CommandSequence::reindent(Json& rows, int target) const {
  if (rows.empty()) {
    return false;
  }

  const int base = CommandRows::levelOf(rows.front());
  const int depth = target == size() ? 0 : indent(target);
  if (base < 0 || depth < 0) {
    return false;
  }

  // A direct text append can start with a continuation. Array inserts
  // separately require a complete first block.
  int head = CommandRows::parentCode(CommandRows::codeOf(rows.front()));
  int level = base;
  for (auto& row : rows) {
    const int type = CommandRows::codeOf(row);
    const int owner = CommandRows::parentCode(type);
    const bool attached = owner >= 0;
    if (attached && owner != head) {
      return false;
    }

    if (!attached) {
      head = type;
      level = CommandRows::levelOf(row);
    } else if (CommandRows::levelOf(row) < 0 && !row.at("indent").is_null()) {
      return false;
    }

    if (type < 0 || level < base || level - base > std::numeric_limits<int>::max() - depth) {
      return false;
    }

    // A same-depth transfer keeps the imported representation intact.
    if (base != depth || (!attached && !row.contains("indent"))) {
      row.update({{"indent", level - base + depth}});
    }
  }

  return true;
}

void CommandSequence::terminate() {
  if (!insertionPoint(size() - 1) || indent(size() - 1) != 0) {
    m_list.push_back(make(magic_enum::enum_integer(EventCode::Event_Dummy), 0));
  }
}

int CommandSequence::splice(int index, const Json& rows) {
  m_list.insert(m_list.begin() + index, rows.begin(), rows.end());
  terminate();
  return index;
}

} // namespace rpgm
