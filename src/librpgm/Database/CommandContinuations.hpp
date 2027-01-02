#pragma once

#include "Database/CommandPairs.hpp"
#include "Database/EventCode.hpp"
#include "Database/MovementDraft.hpp"
#include <algorithm>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace rpgm::continuations {
using Json = nlohmann::ordered_json;

constexpr bool supports(int code) {
  return code == magic_enum::enum_integer(EventCode::Set_Movement_Route) || code == magic_enum::enum_integer(EventCode::Shop_Processing) ||
         code == magic_enum::enum_integer(EventCode::Plugin_Command_del_MZ);
}

inline const Json* parameters(const Json& command) {
  const auto it = command.find("parameters");
  return it != command.end() && it->is_array() ? &*it : nullptr;
}

inline const Json* payload(const Json& command) {
  const auto* args = parameters(command);
  if (!args || !command.contains("code")) {
    return nullptr;
  }

  if (command.at("code") == magic_enum::enum_integer(EventCode::Set_Movement_Route) && args->size() > 1) {
    const auto& route = args->at(1);
    const auto list = route.find("list");
    if (list != route.end() && list->is_array()) {
      return &*list;
    }
  }

  if (command.at("code") == magic_enum::enum_integer(EventCode::Plugin_Command_del_MZ) && args->size() > 3 && args->at(3).is_object()) {
    return &args->at(3);
  }

  return nullptr;
}

inline std::string display(const Json& value) {
  return value.is_string() ? value.get<std::string>() : value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

inline Json expand(const Json& head) {
  Json result = Json::array({head});
  const auto* data = payload(head);
  if (!data) {
    return result;
  }

  const auto child = CommandPairs::continuation(head.at("code").get<EventCode>());
  if (!child) {
    return result;
  }

  const auto append = [&](const Json& value) {
    result.push_back({{"code", magic_enum::enum_integer(*child)}, {"indent", head.contains("indent") ? head.at("indent") : Json(0)}, {"parameters", Json::array({value})}});
  };

  if (head.at("code") == magic_enum::enum_integer(EventCode::Set_Movement_Route)) {
    // The route's terminating dummy lives only inside the movement route.
    for (const auto& step : *data) {
      if (&step == &data->back() && step.contains("code") && step.at("code") == magic_enum::enum_integer(EventCode::Event_Dummy)) {
        break;
      }

      append(step);
    }
  } else {
    for (const auto& [key, value] : data->items()) {
      append(key + " = " + display(value));
    }
  }

  return result;
}

// A shop is the exception. Every shop continuation is a separate product, with the
// purchase-only flag stored once on the parent. Present the same form for each.
inline Json merged(const Json& list, int first, int row) {
  const auto& head = list[first];
  if (first == row || head.at("code") != magic_enum::enum_integer(EventCode::Shop_Processing)) {
    return head;
  }

  const auto* shop = parameters(head);
  const auto* good = parameters(list[row]);
  if (!shop || shop->size() < 5 || !good || good->size() < 4) {
    return nullptr;
  }

  auto form = head;
  for (int i = 0; i < 4; ++i) {
    form["parameters"][i] = (*good)[i];
  }

  return form;
}

// Keep plugin-provided captions. They can be localized and need not match
// the argument keys. Scripted summaries with no recognizable fields survive.
inline void updatePlugin(Json& rows, const Json& list, int first, int last) {
  const auto* before = payload(list[first]);
  const auto* after = payload(rows.front());
  if (!before || !after || first == last) {
    return;
  }

  Json result = Json::array({rows.front()});
  std::vector<std::string> seen;
  for (int i = first + 1; i <= last; ++i) {
    auto record = list[i];
    auto* args = parameters(record);
    if (args && !args->empty() && args->front().is_string()) {
      auto& line = record["parameters"][0].get_ref<std::string&>();
      const auto separator = line.find(" = ");
      if (separator != std::string::npos) {
        auto match = before->find(line.substr(0, separator));
        if (match == before->end()) {
          const auto oldValue = line.substr(separator + 3);
          for (auto it = before->begin(); it != before->end(); ++it) {
            if (std::find(seen.begin(), seen.end(), it.key()) == seen.end() && display(*it) == oldValue) {
              match = it;
              break;
            }
          }
        }

        if (match != before->end()) {
          seen.push_back(match.key());
          const auto next = after->find(match.key());
          if (next == after->end()) {
            continue;
          }

          if (*next != *match) {
            line.replace(separator + 3, std::string::npos, display(*next));
          }
        }
      }
    }

    result.push_back(std::move(record));
  }

  size_t index = 0;
  for (const auto& [key, value] : after->items()) {
    ++index;
    if (!before->contains(key)) {
      result.push_back(rows[index]);
    }
  }

  rows = std::move(result);
}

// Some imports repeat a full set of display rows after the actual steps.
// Never trim an incomplete copy or an extra row carrying plugin data.
inline bool repeatedRoute(const Json& steps, const Json& list, int first, int last) {
  if (steps.empty() || !steps.back().contains("code") || steps.back().at("code") != magic_enum::enum_integer(EventCode::Event_Dummy)) {
    return false;
  }

  const auto count = steps.size() - 1;
  const auto children = static_cast<std::size_t>(last - first);
  if (count == 0 || children <= count || children % count != 0) {
    return false;
  }

  for (std::size_t offset = 0; offset < children; ++offset) {
    const auto& row = list.at(first + 1 + offset);
    const auto* args = parameters(row);
    if (args == nullptr || args->empty() || args->front() != steps.at(offset % count)) {
      return false;
    }

    if (offset >= count && (args->size() != 1 || row.size() != (row.contains("indent") ? 3U : 2U))) {
      return false;
    }
  }

  return true;
}

// Editing one step can make it identical to a neighbour. Keep the existing
// display row and its plugin operands when the route has not been reordered.
inline bool editRouteStep(Json& list, int first, int last, const Json& before, const Json& after) {
  if (before.size() != after.size() || before.empty() || before.back() != after.back() || !before.back().contains("code") ||
      before.back().at("code") != magic_enum::enum_integer(EventCode::Event_Dummy)) {
    return false;
  }

  std::size_t step = 0;
  Json* operand = nullptr;
  const Json* replacement = nullptr;
  for (int row = first + 1; row <= last; ++row) {
    auto& record = list.at(row);
    const auto* args = parameters(record);
    if (args == nullptr) {
      return false;
    }

    if (args->empty()) {
      continue;
    }

    if (step >= before.size() - 1 || args->front() != before.at(step)) {
      return false;
    }

    if (before.at(step) != after.at(step)) {
      if (operand != nullptr) {
        return false;
      }

      operand = &record.at("parameters").front();
      replacement = &after.at(step);
    }

    ++step;
  }

  if (step != before.size() - 1 || operand == nullptr) {
    return false;
  }

  *operand = *replacement;
  return true;
}

inline bool collectRouteRows(const Json& list, int first, int last, const Json& steps, std::vector<int>& records, std::vector<int>& blanks) {
  for (int row = first + 1; row <= last; ++row) {
    const auto* args = parameters(list.at(row));
    if (args == nullptr) {
      return false;
    }

    if (args->empty()) {
      blanks.push_back(row);
      continue;
    }

    if (records.size() >= steps.size() || args->front() != steps.at(records.size())) {
      return false;
    }

    records.push_back(row);
  }

  const bool hasStop = !steps.empty() && steps.back().contains("code") && steps.back().at("code") == magic_enum::enum_integer(EventCode::Event_Dummy);
  return records.size() == steps.size() - (hasStop ? 1 : 0);
}

// Parameter edits and a reorder can produce identical final commands. Only
// the draft knows which original display row belongs to each surviving step.
inline bool mapRouteRows(Json& rows, const Json& list, int first, int last, const MovementDraft& draft) {
  const auto* steps = payload(list.at(first));
  const auto* edited = payload(rows.front());
  const auto& sources = draft.sources();
  if (steps == nullptr || sources.empty() || sources.size() != rows.size() || edited == nullptr || *edited != draft.steps()) {
    return false;
  }

  std::vector<int> records;
  std::vector<int> blanks;
  // The draft supplies a stop even when the original route omitted it.
  // Partial and repeated display groups still need value-based reconciliation.
  if (!collectRouteRows(list, first, last, *steps, records, blanks) || sources.back() != records.size()) {
    return false;
  }

  for (std::size_t index = 0; index + 1 < sources.size(); ++index) {
    const auto source = sources.at(index);
    if (source) {
      auto& row = rows.at(index + 1);
      auto record = list.at(records.at(*source));
      record.at("parameters").front() = std::move(row.at("parameters").front());
      row = std::move(record);
    }
  }

  for (const int blank : blanks) {
    const auto offset = std::min(rows.size(), static_cast<std::size_t>(blank - first));
    rows.insert(rows.begin() + static_cast<Json::difference_type>(offset), list.at(blank));
  }

  return true;
}

inline void updateRoute(Json& rows, const Json& list, int first, int last) {
  // Claim identical steps in source order before matching edits to their old slots.
  std::map<Json, std::vector<int>> positions;
  for (int row = last; row > first; --row) {
    const auto* args = parameters(list.at(row));
    if (args != nullptr && !args->empty()) {
      positions.try_emplace(args->front()).first->second.push_back(row);
    }
  }

  std::vector<bool> used(last - first);
  std::vector<int> source(rows.size(), -1);
  for (std::size_t index = 1; index < rows.size(); ++index) {
    const auto match = positions.find(rows.at(index).at("parameters").front());
    if (match == positions.end() || match->second.empty()) {
      continue;
    }

    const int row = match->second.back();
    match->second.pop_back();
    used.at(row - first - 1) = true;
    source.at(index) = row;
  }

  for (size_t i = 1; i < rows.size(); ++i) {
    if (source[i] < 0 && i <= used.size() && !used[i - 1]) {
      source[i] = first + int(i);
      used[i - 1] = true;
    }
  }

  auto next = used.begin();
  for (size_t i = 1; i < rows.size(); ++i) {
    if (source[i] < 0) {
      next = std::find(next, used.end(), false);
      if (next == used.end()) {
        continue;
      }

      source[i] = first + 1 + int(next - used.begin());
      ++next;
    }

    auto record = list[source[i]];
    if (parameters(record)) {
      record["parameters"][0] = rows[i]["parameters"][0];
      rows[i] = std::move(record);
    }
  }
}

inline int replace(Json& list, int first, int last, int row, const Json& command, const MovementDraft* movement = nullptr) {
  const auto& head = list[first];
  if (!command.contains("code") || command["code"] != head["code"]) {
    return -1;
  }

  auto edited = head;
  edited.update(command);
  edited["indent"] = head.contains("indent") ? head["indent"] : Json(0);
  if (head.at("code") == magic_enum::enum_integer(EventCode::Shop_Processing)) {
    const auto* args = parameters(edited);
    if (!args || args->size() < 5 || !parameters(head) || parameters(head)->size() < 5 || !parameters(list[row]) || parameters(list[row])->size() < 4) {
      return -1;
    }

    for (int i = 0; i < 4; ++i) {
      list[row]["parameters"][i] = (*args)[i];
    }

    list[first]["parameters"][4] = (*args)[4];
    return row;
  }

  const auto* before = payload(head);
  const auto* after = payload(edited);
  if (!after) {
    return -1;
  }

  // MZ argument labels and additional continuation fields belong to one command.
  const bool plugin = head.at("code") == magic_enum::enum_integer(EventCode::Plugin_Command_del_MZ);
  const bool sameCommand = !plugin || (before != nullptr && head.at("parameters").at(0) == edited.at("parameters").at(0) && head.at("parameters").at(1) == edited.at("parameters").at(1));
  if (!plugin && movement != nullptr && before != nullptr) {
    auto mapped = expand(edited);
    if (mapRouteRows(mapped, list, first, last, *movement)) {
      list.erase(list.begin() + first, list.begin() + last + 1);
      list.insert(list.begin() + first, mapped.begin(), mapped.end());
      return first;
    }
  }

  if (sameCommand && before != nullptr && *before == *after) {
    if (!plugin && edited.at("parameters") != head.at("parameters") && repeatedRoute(*before, list, first, last)) {
      const auto tail = list.begin() + first + static_cast<Json::difference_type>(before->size());
      list.erase(tail, list.begin() + last + 1);
    }

    list[first] = std::move(edited);
    return first;
  }

  if (!plugin && before != nullptr && editRouteStep(list, first, last, *before, *after)) {
    list.at(first) = std::move(edited);
    return first;
  }

  auto rows = expand(edited);
  if (head.at("code") == magic_enum::enum_integer(EventCode::Set_Movement_Route)) {
    updateRoute(rows, list, first, last);
  } else if (sameCommand) {
    updatePlugin(rows, list, first, last);
  }

  list.erase(list.begin() + first, list.begin() + last + 1);
  list.insert(list.begin() + first, rows.begin(), rows.end());
  return first;
}
} // namespace rpgm::continuations
