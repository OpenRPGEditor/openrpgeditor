#pragma once
#include "Editor/Map/Commands/CommandContinuations.hpp"
#include <algorithm>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace editor {
// Commands are stored as a flat list. The zero-code row at the end of each
// body is an insertion point, not an independently movable command.
class EventCommandEditor {
public:
  using Json = nlohmann::ordered_json;

  struct Range {
    int first = -1;
    int last = -1; // inclusive
  };

  explicit EventCommandEditor(Json& list)
  : m_list(list) {}

  [[nodiscard]] Range block(int row) const {
    const int level = indent(row);
    if (level < 0 || code(row) <= 0) {
      return {};
    }

    int first = row;
    if (const int owner = parent(code(row)); owner > 0) {
      while (--first >= 0 && indent(first) >= level) {
        if (indent(first) != level) {
          continue;
        }

        if (code(first) == owner) {
          break;
        }

        if (parent(code(first)) != owner || code(first) == endCode(owner)) {
          return {};
        }
      }

      if (code(first) != owner || indent(first) != level) {
        return {};
      }
    }

    const int head = code(first);
    const int end = endCode(head);
    int last = first;
    if (end && (head != 301 || code(first + 1) == 601)) {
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

    while (indent(last + 1) == level && parent(code(last + 1)) == head) {
      ++last;
    }

    return {first, last};
  }

  [[nodiscard]] bool generated(int row) const {
    return endCode(parent(code(row))) != 0;
  }

  [[nodiscard]] int elseRow(int row) const {
    if (code(row) != 111) {
      return -1;
    }

    const auto span = block(row);
    for (int i = row + 1; i < span.last; ++i) {
      if (code(i) == 411 && indent(i) == indent(row)) {
        return i;
      }
    }

    return -1;
  }

  // Only the direct Else belongs to this opener. A nested conditional can
  // have its own Else at any depth within either arm.
  bool setElseBranch(int row, bool enabled) {
    const auto span = block(row);
    if (span.first != row || code(row) != 111 || span.last <= row || indent(row) == std::numeric_limits<int>::max()) {
      return false;
    }

    const int marker = elseRow(row);
    if (enabled && marker < 0) {
      const int level = indent(row);
      m_list.insert(m_list.begin() + span.last, {make(411, level), make(0, level + 1)});
    } else if (!enabled && marker >= 0) {
      m_list.erase(m_list.begin() + marker, m_list.begin() + span.last);
    }

    return true;
  }

  // Branch headers own only their own body. The shared End row selects
  // backwards to the last arm. Ctrl selects every arm including the opener.
  [[nodiscard]] Range arm(int row) const {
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

    if (start == whole.first && (code(start) == 102 || code(start) == 301)) {
      return whole;
    }

    int next = start + 1;
    while (next < whole.last && indent(next) > indent(start)) {
      ++next;
    }

    return {start, next == whole.last ? next : next - 1};
  }

  // Returns the final hidden row. Keep separators and closing markers visible.
  [[nodiscard]] int foldEnd(int row) const {
    if (row < 0 || row >= size() || code(row) <= 0) {
      return row;
    }

    if (code(row) == 118) {
      return labelEnd(row);
    }

    const auto whole = block(row);
    if (whole.first < 0 || row == whole.last) {
      return row;
    }

    if (!endCode(code(whole.first))) {
      return row == whole.first ? whole.last : row;
    }

    if (row == whole.first && (code(row) == 102 || code(row) == 301)) {
      return whole.last - 1;
    }

    int i = row + 1;
    while (i < whole.last && indent(i) > indent(row)) {
      ++i;
    }

    return i - 1;
  }

  // The separator stays under the cursor while the clipboard addresses the
  // arm before it. Never include the next marker in that editable range.
  [[nodiscard]] Range previousArm(int row) const {
    const int type = code(row);
    if (type == 118) {
      for (int i = row - 1; i >= 0 && indent(i) >= indent(row); --i) {
        if (indent(i) != indent(row)) {
          continue;
        }

        if (code(i) == 0) {
          break;
        }

        if (code(i) == 118) {
          return {i, row - 1};
        }
      }

      return {};
    }

    if (type != 411 && type != 402 && type != 403) {
      return {};
    }

    const auto owner = block(row);
    if (owner.first < 0) {
      return {};
    }

    for (int i = row - 1; i >= owner.first; --i) {
      if (indent(i) != indent(row)) {
        continue;
      }

      if (code(i) == 111 || code(i) == 402 || code(i) == 403) {
        return arm(i);
      }

      break;
    }

    return {};
  }

  // Alt alternates between the two partners of a marker. A label instead
  // brackets the commands up to the next label or end of its own scope.
  [[nodiscard]] Range partnerSelection(int row, bool reverse) const {
    if (reverse) {
      const auto prior = previousArm(row);
      if (prior.first >= 0) {
        return prior;
      }
    }

    return code(row) == 118 ? Range{row, labelEnd(row)} : arm(row);
  }

  [[nodiscard]] Range selection(int anchor, int row, bool whole = false) const {
    auto current = arm(row);
    if (current.first < 0) {
      return {};
    }

    if (whole && code(row) > 0) {
      current = code(row) == 118 ? Range{row, labelEnd(row)} : block(row);
    }

    if (anchor < 0 || anchor == row) {
      return current;
    }

    const auto start = arm(anchor);
    if (start.first < 0) {
      return current;
    }

    if (code(row) == 0 && (row > start.last || indent(row) > 0)) {
      return start;
    }

    const auto targetBlock = block(row);
    if (!whole && targetBlock.first >= 0 && (endCode(code(row)) || code(row) == 412)) {
      current = targetBlock;
    }

    // Shift stops at branch separators. An explicit whole-block selection
    // is the only way to extend a partial arm across its sibling.
    if (!whole) {
      for (int i = std::min(start.last, current.last) + 1; i < std::max(start.first, current.first); ++i) {
        const int marker = code(i);
        if (marker == 411 || marker == 402 || marker == 403 || (marker >= 601 && marker <= 603)) {
          return current;
        }
      }
    }

    if (!whole) {
      // A Shift gesture between children of distinct peer blocks must not
      // leave either opener or its closing marker behind.
      const auto a = ownerBlock(anchor);
      const auto b = ownerBlock(row);
      if (a.first >= 0 && b.first >= 0 && a.first != b.first) {
        if (indent(a.first) == indent(b.first)) {
          return {std::min(a.first, b.first), std::max(a.last, b.last)};
        }

        if (indent(anchor) != indent(row)) {
          return b;
        }
      }

      if (targetBlock.first >= 0 && (endCode(code(row)) || code(row) == 412)) {
        return targetBlock;
      }
    }

    Range range{std::min(start.first, current.first), std::max(start.last, current.last)};
    if (range.first == start.first && range.last == start.last) {
      return start;
    }

    if (range.first == current.first && range.last == current.last) {
      return current;
    }

    // When crossing from one arm to another include the shared opener and
    // closer. Skip complete subtrees to avoid rescanning every inner row.
    for (int i = range.first; i <= range.last;) {
      if (code(i) == 0) {
        ++i;
        continue;
      }

      const auto span = block(i);
      if (span.first < 0) {
        return {};
      }

      range.first = std::min(range.first, span.first);
      range.last = std::max(range.last, span.last);
      i = span.last + 1;
    }

    return range;
  }

  // Protect arm boundaries and blank insertion rows. Only a sequence of
  // complete sibling commands can be transferred to the clipboard.
  [[nodiscard]] Range editable(Range range) const {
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

    if (code(range.last) == 0) {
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

  [[nodiscard]] Json copy(Range selection) const {
    const auto span = editable(selection);
    if (span.first < 0) {
      return Json::array();
    }

    return Json(m_list.begin() + span.first, m_list.begin() + span.last + 1);
  }

  bool erase(Range selection) {
    const auto span = editable(selection);
    if (span.first < 0) {
      return false;
    }

    m_list.erase(m_list.begin() + span.first, m_list.begin() + span.last + 1);
    terminate();
    return true;
  }

  [[nodiscard]] Json copy(int row) const {
    return copy(block(row));
  }

  bool erase(int row) {
    return erase(block(row));
  }

  // Both indices refer to the original list. A drop on an inner blank line
  // enters that body. Dropping on a continuation targets its whole command.
  int move(int row, int before) {
    auto range = block(row);
    const int target = destination(before);
    if (range.first < 0 || target < 0 || (target >= range.first && target <= range.last)) {
      return -1;
    }

    auto commands = copy(row);
    if (!reindent(commands, target)) {
      return -1;
    }

    const int index = target > range.last ? target - (range.last - range.first + 1) : target;
    m_list.erase(m_list.begin() + range.first, m_list.begin() + range.last + 1);
    return splice(index, commands);
  }

  int insert(int before, const Json& commands) {
    const int target = destination(before);
    if (target < 0) {
      return -1;
    }

    auto rows = commands.is_array() ? commands : expand(commands);
    if (!rows.is_array() || rows.empty()) {
      return -1;
    }

    if (!commands.is_array() && (codeOf(commands) == 401 || codeOf(commands) == 405)) {
      const int head = parent(codeOf(commands));
      if (before > 0 && (code(before - 1) == head || code(before - 1) == codeOf(commands)) && indent(before - 1) == indent(before)) {
        if (!reindent(rows, before)) {
          return -1;
        }

        return splice(before, rows);
      }

      auto header = make(head, levelOf(commands), head == 101 ? Json::array({"", 0, 0, 2}) : Json::array({2, false}));
      rows.insert(rows.begin(), header);
    }

    if (!reindent(rows, target)) {
      return -1;
    }

    EventCommandEditor check(rows);
    for (int i = 0; i < check.size();) {
      auto range = check.block(i);
      if (range.first != i || check.indent(i) != check.indent(0)) {
        return -1;
      }

      i = range.last + 1;
    }

    return splice(target, rows);
  }

  // Build an empty body for each branch generated by a single new command.
  [[nodiscard]] static Json expand(const Json& command) {
    const int type = codeOf(command);
    const int depth = levelOf(command);
    if (type <= 0 || depth < 0 || depth == std::numeric_limits<int>::max()) {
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

    auto add = [&](int code, Json parameters = Json::array()) {
      rows.push_back(make(code, depth + (code == 0), std::move(parameters)));
    };

    switch (type) {
    case 101:
    case 105:
      add(type + 300, {""});
      break;
    case 111:
    case 112:
      add(0);
      add(endCode(type));
      break;
    case 102: {
      if (args.empty() || !args[0].is_array() || args[0].empty()) {
        return Json::array();
      }

      int i = 0;
      for (const auto& label : args[0]) {
        if (!label.is_string()) {
          return Json::array();
        }

        add(402, {i++, label});
        add(0);
      }

      if (args.size() > 1 && args[1] == -2) {
        add(403);
        add(0);
      }

      add(404);
      break;
    }
    case 301: {
      const bool escape = args.size() > 2 && args[2] == true;
      const bool lose = args.size() > 3 && args[3] == true;
      if (escape || lose) {
        add(601);
        add(0);
        if (escape) {
          add(602);
          add(0);
        }

        if (lose) {
          add(603);
          add(0);
        }

        add(604);
      }

      break;
    }
    case 401:
    case 405:
    case 108:
    case 355: {
      if (args.empty() || !args[0].is_string()) {
        return Json::array();
      }

      const auto& text = args[0].get_ref<const std::string&>();
      size_t start = 0;
      for (;;) {
        const auto next = text.find('\n', start);
        auto line = text.substr(start, next - start);
        if (next != std::string::npos && !line.empty() && line.back() == '\r') {
          line.pop_back();
        }

        if (!start) {
          rows[0]["parameters"][0] = line;
        } else {
          add(type < 400 ? type + 300 : type, {line});
        }

        if (next == std::string::npos) {
          break;
        }

        start = next + 1;
      }

      break;
    }
    }

    return rows;
  }

  [[nodiscard]] Json merged(int row) const {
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

  // The header owns display settings. 401 (dialogue) and 405 (scrolling
  // text) carry one line each with the same indentation as their header.
  [[nodiscard]] std::optional<std::string> messageText(int row) const {
    if (code(row) != 101 && code(row) != 105) {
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

  // Build the whole replacement before changing the list. Keep extensions on
  // existing lines, even when batch entry moves them to another message.
  int setMessage(int row, const Json& header, std::string_view text, bool inserting, bool batch) {
    const int type = codeOf(header);
    if ((type != 101 && type != 105) || !continuations::parameters(header) || (!inserting && code(row) != type)) {
      return -1;
    }

    Range previous;
    if (!inserting) {
      const auto original = messageText(row);
      if (!original) {
        return -1;
      }

      if ((!batch || type == 105) && *original == text) {
        return replace(row, header);
      }

      previous = block(row);
    }

    const int depth = inserting ? 0 : indent(row);
    auto lines = expand(make(type + 300, depth, {std::string(text)}));
    if (lines.empty() || (type == 101 && !batch && lines.size() > 4)) {
      return -1;
    }

    auto first = inserting ? header : m_list[row];
    first.update(header);
    first["indent"] = depth;
    Json rows = Json::array({first});
    for (size_t i = 0; i < lines.size(); ++i) {
      if (type == 101 && i && i % 4 == 0) {
        rows.push_back(make(101, depth, first["parameters"]));
      }

      if (!inserting && i < size_t(previous.last - row)) {
        auto existing = m_list[row + 1 + i];
        existing["parameters"][0] = std::move(lines[i]["parameters"][0]);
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

  int replace(int row, const Json& command) {
    const auto span = block(row);
    if (span.first >= 0 && continuations::supports(code(span.first))) {
      return continuations::replace(m_list, span.first, span.last, row, command);
    }

    const auto range = lines(row);
    if (range.first < 0 || codeOf(command) != code(range.first)) {
      return -1;
    }

    auto edited = m_list[range.first];
    edited.update(command);
    edited["indent"] = indent(range.first);
    const int type = codeOf(edited);
    if (type == 102 || type == 301) {
      return replaceBranches(range.first, edited);
    }

    if (type == 108 || type == 355 || type == 401 || type == 405) {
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

private:
  // Choices are identified by their numeric slot, battles by outcome.
  // Keep each body and its own terminator. Refuse to silently drop a nonempty
  // body if an edit disables that outcome or shortens the choice list.
  int replaceBranches(int row, const Json& command) {
    const auto range = block(row);
    auto skeleton = expand(command);
    if (skeleton.empty()) {
      return -1;
    }

    std::map<std::pair<int, int>, Range> bodies;
    int slot = 0;
    for (int i = row + 1; i < range.last;) {
      const int start = i++;
      while (i < range.last && indent(i) > indent(row)) {
        ++i;
      }

      auto key = std::pair{code(start), code(start) == 402 ? slot++ : 0};
      if (!bodies.emplace(key, Range{start, i - 1}).second) {
        return -1;
      }
    }

    auto result = Json::array({skeleton.front()});
    slot = 0;
    for (size_t i = 1; i + 1 < skeleton.size(); i += 2) {
      const int type = codeOf(skeleton[i]);
      auto branch = bodies.find({type, type == 402 ? slot++ : 0});
      if (branch == bodies.end()) {
        result.push_back(skeleton[i]);
        result.push_back(skeleton[i + 1]);
        continue;
      }

      const auto [start, last] = branch->second;
      auto header = m_list[start];
      if (type == 402) {
        header["parameters"] = skeleton[i]["parameters"];
      }

      result.push_back(std::move(header));
      result.insert(result.end(), m_list.begin() + start + 1, m_list.begin() + last + 1);
      bodies.erase(branch);
    }

    for (const auto& entry : bodies) {
      const auto [start, last] = entry.second;
      if (last != start + 1 || code(last) != 0) {
        return -1;
      }
    }

    if (skeleton.size() > 1) {
      result.push_back(range.last == row ? skeleton.back() : m_list[range.last]);
    }

    m_list.erase(m_list.begin() + row, m_list.begin() + range.last + 1);
    return splice(row, result);
  }

  Range ownerBlock(int row) const {
    if (endCode(code(row)) || generated(row)) {
      return block(row);
    }

    const int level = indent(row);
    if (level <= 0) {
      return {};
    }

    for (int i = row - 1; i >= 0; --i) {
      if (indent(i) >= level) {
        continue;
      }

      if (!endCode(code(i)) && !generated(i)) {
        return {};
      }

      const auto span = block(i);
      return span.last >= row ? span : Range{};
    }

    return {};
  }

  int labelEnd(int row) const {
    int next = row + 1;
    while (next < size() && indent(next) >= indent(row)) {
      if (indent(next) == indent(row) && (code(next) == 118 || code(next) == 0)) {
        break;
      }

      ++next;
    }

    return next - 1;
  }

  Json& m_list;

  int size() const {
    return m_list.is_array() ? int(m_list.size()) : -1;
  }

  static int integer(const Json& row, const char* field, int fallback = -1) {
    auto it = row.find(field);
    if (it == row.end()) {
      return fallback;
    }

    return it->is_number_integer() && *it >= 0 && *it <= std::numeric_limits<int>::max() ? it->get<int>() : -1;
  }

  static int codeOf(const Json& row) {
    return integer(row, "code");
  }

  static int levelOf(const Json& row) {
    return integer(row, "indent", 0);
  }

  int code(int row) const {
    return row >= 0 && row < size() ? codeOf(m_list[row]) : -1;
  }

  int indent(int row) const {
    return row >= 0 && row < size() ? levelOf(m_list[row]) : -1;
  }

  static Json make(int code, int indent, Json parameters = Json::array()) {
    return {{"code", code}, {"indent", indent}, {"parameters", std::move(parameters)}};
  }

  static int endCode(int code) {
    switch (code) {
    case 102:
      return 404;
    case 111:
      return 412;
    case 112:
      return 413;
    case 301:
      return 604;
    default:
      return 0;
    }
  }

  static int parent(int code) {
    switch (code) {
    case 401:
      return 101;
    case 402:
    case 403:
    case 404:
      return 102;
    case 405:
      return 105;
    case 408:
      return 108;
    case 411:
    case 412:
      return 111;
    case 413:
      return 112;
    case 505:
      return 205;
    case 601:
    case 602:
    case 603:
    case 604:
      return 301;
    case 605:
      return 302;
    case 655:
      return 355;
    case 657:
      return 357;
    default:
      return -1;
    }
  }

  Range lines(int row) const {
    auto range = block(row);
    if (range.first < 0) {
      return {};
    }

    const int head = code(range.first);
    if (head == 108 || head == 355) {
      return range;
    }

    if ((head == 101 || head == 105) && row > range.first) {
      return {range.first + 1, range.last};
    }

    return {row, row};
  }

  int destination(int before) const {
    if (before < 0 || before > size()) {
      return -1;
    }

    if (before == size()) {
      return before > 0 && code(before - 1) == 0 && indent(before - 1) == 0 ? before - 1 : before;
    }

    return parent(code(before)) > 0 ? block(before).first : before;
  }

  bool reindent(Json& rows, int target) const {
    if (rows.empty()) {
      return false;
    }

    const int base = levelOf(rows.front());
    const int depth = target == size() ? 0 : indent(target);
    if (base < 0 || depth < 0) {
      return false;
    }

    for (auto& row : rows) {
      const int level = levelOf(row);
      if (codeOf(row) < 0 || level < base || level - base > std::numeric_limits<int>::max() - depth) {
        return false;
      }

      if (level != level - base + depth || !row.contains("indent")) {
        row["indent"] = level - base + depth;
      }
    }

    return true;
  }

  void terminate() {
    if (code(size() - 1) != 0 || indent(size() - 1) != 0) {
      m_list.push_back(make(0, 0));
    }
  }

  int splice(int index, const Json& rows) {
    m_list.insert(m_list.begin() + index, rows.begin(), rows.end());
    terminate();
    return index;
  }
};
} // namespace editor
