#ifndef RPGM_COMMAND_ROWS_HPP
#define RPGM_COMMAND_ROWS_HPP

#include "Database/CommandPairs.hpp"
#include "Database/EventCode.hpp"
#include "Database/JsonInteger.hpp"
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <vector>

class IEventCommand;
template <typename T>
class TrackedVector;

class CommandRows {
public:
  static constexpr std::optional<EventCode> continuationOwner(EventCode code) {
    const auto pair = rpgm::CommandPairs::lookup(code);
    return pair && pair->role == rpgm::CommandPairs::Role::Continuation ? std::optional{pair->parent} : std::nullopt;
  }

  static constexpr int parentCode(int code) {
    if (code >= 0) {
      if (const auto owner = continuationOwner(static_cast<EventCode>(code))) {
        return static_cast<int>(*owner);
      }
    }

    return -1;
  }

  void parse(const nlohmann::ordered_json& list);

  // Compact valid groups into typed parents. Invalid groups keep one empty
  // slot per source row so search results still address the original list.
  static void parseList(const nlohmann::ordered_json& list, TrackedVector<std::shared_ptr<IEventCommand>>& commands);

  [[nodiscard]] const IEventCommand* command(int row) const {
    const int first = selectionRow(row);
    return first < 0 ? nullptr : m_rows.at(first).node.get();
  }

  [[nodiscard]] static int codeOf(const nlohmann::ordered_json& record) {
    return field(record, "code", -1);
  }

  [[nodiscard]] static int levelOf(const nlohmann::ordered_json& record) {
    return field(record, "indent", 0);
  }

  void load(const nlohmann::ordered_json& list) {
    m_rows.clear();
    if (!list.is_array()) {
      return;
    }

    m_rows.reserve(list.size());
    for (const auto& record : list) {
      const int code = codeOf(record);
      const int owner = parentCode(code);
      int first = rowCount();
      // CommandParser consumes adjacent continuation codes even when their saved depth differs.
      if (owner >= 0 && !m_rows.empty()) {
        const int previous = m_rows.back().first;
        if (m_rows.at(previous).code == owner) {
          first = previous;
        }
      }

      // Some projects store null on attached rows. Inherit the display
      // depth only. The typed node keeps the original optional indent.
      const auto depth = record.find("indent");
      const bool inherited = first < rowCount() && (depth == record.end() || depth->is_null());
      const int indent = inherited ? m_rows.at(first).indent : levelOf(record);
      m_rows.push_back({.code = code, .indent = indent, .first = first, .last = rowCount(), .node = nullptr});
      m_rows.at(first).last = rowCount() - 1;
    }
  }

  struct Row {
    int code;
    int indent;
    int first;
    int last;
    std::shared_ptr<IEventCommand> node;
  };

  [[nodiscard]] int rowCount() const {
    return static_cast<int>(m_rows.size());
  }

  [[nodiscard]] int selectionRow(int row) const {
    return row >= 0 && row < rowCount() ? m_rows.at(row).first : -1;
  }

  [[nodiscard]] const Row& at(int index) const {
    return m_rows.at(index);
  }

  [[nodiscard]] const Row& operator[](int index) const {
    return at(index);
  }

private:
  static int field(const nlohmann::ordered_json& record, const char* name, int fallback) {
    const auto value = record.find(name);
    if (value == record.end()) {
      return fallback;
    }

    const auto number = rpgm::wholeNumber(*value);
    return number && *number >= 0 ? *number : -1;
  }

  std::vector<Row> m_rows;
};

#endif
