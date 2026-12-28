#pragma once

#include "Database/CommandPairs.hpp"
#include "Database/EventCode.hpp"
#include <algorithm>
#include <magic_enum/magic_enum.hpp>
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

inline void updateRoute(Json& rows, const Json& list, int first, int last) {
  // Carry extension data with steps when reordering. Match edits in their
  // original slot only after unchanged steps have claimed their records.
  std::vector<bool> used(last - first);
  std::vector<int> source(rows.size(), -1);
  for (size_t i = 1; i < rows.size(); ++i) {
    for (int j = first + 1; j <= last; ++j) {
      const auto* args = parameters(list[j]);
      if (!used[j - first - 1] && args && !args->empty() && args->front() == rows[i]["parameters"][0]) {
        used[j - first - 1] = true;
        source[i] = j;
        break;
      }
    }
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

inline int replace(Json& list, int first, int last, int row, const Json& command) {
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
  if (sameCommand && before != nullptr && *before == *after) {
    list[first] = std::move(edited);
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
