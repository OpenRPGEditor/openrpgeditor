#ifndef RPGM_COMMAND_ROWS_HPP
#define RPGM_COMMAND_ROWS_HPP

#include "Database/EventCode.hpp"
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <vector>

class IEventCommand;

class CommandRows {
public:
  static constexpr std::optional<EventCode> continuationOwner(EventCode code) {
    switch (code) {
    case EventCode::Next_Text:
      return EventCode::Show_Text;
    case EventCode::Next_Scrolling_Text:
      return EventCode::Show_Scrolling_Text;
    case EventCode::Next_Comment:
      return EventCode::Comment;
    case EventCode::Movement_Route_Step:
      return EventCode::Set_Movement_Route;
    case EventCode::Shop_Processing_Good:
      return EventCode::Shop_Processing;
    case EventCode::Next_Script:
      return EventCode::Script;
    case EventCode::Next_PluginMZ_Command:
      return EventCode::Plugin_Command_del_MZ;
    default:
      return std::nullopt;
    }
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

  [[nodiscard]] const IEventCommand* command(int row) const {
    const int first = selectionRow(row);
    return first < 0 ? nullptr : m_rows.at(first).node.get();
  }

  void load(const nlohmann::ordered_json& list) {
    m_rows.clear();
    if (!list.is_array()) {
      return;
    }

    m_rows.reserve(list.size());
    for (const auto& record : list) {
      const int code = field(record, "code", -1);
      const int indent = field(record, "indent", 0);
      const int owner = parentCode(code);
      int first = rowCount();
      // CommandParser consumes adjacent continuation codes even when their saved depth differs.
      if (owner >= 0 && !m_rows.empty()) {
        const int previous = m_rows.back().first;
        if (m_rows.at(previous).code == owner) {
          first = previous;
        }
      }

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

  [[nodiscard]] const Row& operator[](int index) const {
    return m_rows.at(index);
  }

private:
  static int field(const nlohmann::ordered_json& record, const char* name, int fallback) {
    const auto value = record.find(name);
    if (value == record.end()) {
      return fallback;
    }

    return value->is_number_integer() && *value >= 0 && *value <= std::numeric_limits<int>::max() ? value->get<int>() : -1;
  }

  std::vector<Row> m_rows;
};

#endif
