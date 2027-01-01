#pragma once

#include "Database/CommandRows.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/MapData.hpp"
#include <cstddef>
#include <nlohmann/json.hpp>
#include <utility>

namespace rpgm::mapData {
// Map operations can preserve unknown plugin commands without interpreting their operands.
[[nodiscard]] inline bool validEventCommands(const Json& list) {
  if (!list.is_array()) {
    return false;
  }

  int parent = -1;
  for (const auto& command : list) {
    const auto code = command.find("code");
    const auto params = command.find("parameters");
    if (code == command.end() || !fitsInt(*code) || code->get<int>() < 0 || params == command.end() || !params->is_array()) {
      return false;
    }

    const int owner = CommandRows::parentCode(code->get<int>());
    const bool attached = owner >= 0 && parent == owner;
    const auto indent = command.find("indent");
    if (indent == command.end() || indent->is_null()) {
      if (!attached) {
        return false;
      }
    } else if (!fitsInt(*indent) || indent->get<int>() < 0) {
      return false;
    }

    if (!attached) {
      parent = code->get<int>();
    }
  }

  return true;
}

[[nodiscard]] inline bool validEvents(const Json& entries, int width, int height) {
  if (!entries.is_array()) {
    return false;
  }

  const auto inside = [](const Json& event, const char* key, int limit) {
    const auto coordinate = event.find(key);
    return coordinate != event.end() && fitsInt(*coordinate) && coordinate->get<int>() >= 0 && coordinate->get<int>() < limit;
  };

  for (std::size_t slot = 0; slot < entries.size(); ++slot) {
    const auto& event = entries.at(slot);
    if (event.is_null()) {
      continue;
    }

    const auto id = event.find("id");
    if (slot == 0 || id == event.end() || !fitsInt(*id) || !std::cmp_equal(id->get<int>(), slot)) {
      return false;
    }

    const auto pages = event.find("pages");
    if (!inside(event, "x", width) || !inside(event, "y", height) || pages == event.end() || !pages->is_array()) {
      return false;
    }

    for (const auto& page : *pages) {
      const auto list = page.find("list");
      if (list == page.end() || !validEventCommands(*list)) {
        return false;
      }
    }
  }

  return true;
}
} // namespace rpgm::mapData
