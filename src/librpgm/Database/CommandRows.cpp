#include "Database/CommandRows.hpp"

#include "Database/CommandParser.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/TrackedVector.hpp"
#include <memory>
#include <utility>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

void CommandRows::parse(const nlohmann::ordered_json& list) {
  load(list);
  for (int first = 0; first < rowCount();) {
    auto& head = m_rows.at(first);
    const int end = head.last + 1;
    bool valid = head.code >= 0 && parentCode(head.code) < 0;
    for (int index = first; index < end && valid; ++index) {
      const auto& row = m_rows.at(index);
      const auto& record = list.at(index);
      const auto args = record.find("parameters");
      valid = args != record.end() && validCommandParameters(row.code, *args) && row.indent >= 0 && row.indent < 256;
    }

    // Isolate malformed groups so the following commands keep their original steps.
    if (valid) {
      CommandParser parser;
      auto commands = parser.parse(nlohmann::ordered_json(list.begin() + first, list.begin() + end));
      if (!commands.empty()) {
        head.node = commands.front();
      }
    }

    first = end;
  }
}

void CommandRows::parseList(const nlohmann::ordered_json& list, TrackedVector<std::shared_ptr<IEventCommand>>& commands) {
  CommandRows rows;
  rows.parse(list);
  commands.clear();
  commands.reserve(rows.rowCount());
  for (int first = 0; first < rows.rowCount();) {
    auto& head = rows.m_rows.at(first);
    const int end = head.last + 1;
    if (head.node) {
      commands.push_back(std::move(head.node));
    } else {
      commands.resize(commands.size() + (end - first));
    }

    first = end;
  }
}
