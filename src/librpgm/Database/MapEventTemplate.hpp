#pragma once

#include "Database/Globals.hpp"
#include "Database/MapData.hpp"
#include "Database/MapEventLinks.hpp"
#include "Database/TemplateCommands.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace rpgm::mapData {
struct EventInsertion {
  struct Replacement {
    int id;
    Json record;
  };

  Json inserted;
  std::size_t size{};
  std::vector<Replacement> related;
  std::vector<MapEventLinks::Issue> issues;
};

struct TemplatePlacement {
  int mapId;
  int width;
  int height;
  int slot;
  int column;
  int row;
  Direction direction;
  int limit;

  // Stage changes without touching the live map. The controller can commit
  // the inserted slot and every displaced reference in one undo operation.
  [[nodiscard]] std::optional<EventInsertion> prepare(const Json& current, Json event) const {
    if (mapId <= 0 || !current.is_array() || slot <= 0 || slot > limit || slot == std::numeric_limits<int>::max() || column < 0 || column >= width || row < 0 || row >= height ||
        !TemplateCommands::validEvent(event) || direction == Direction::Retain || !magic_enum::enum_contains(direction) || std::cmp_greater_equal(current.size(), std::numeric_limits<int>::max())) {
      return {};
    }

    const int original = event.value("id", 0);
    event.update(Json{{"id", slot}, {"x", column}, {"y", row}});
    for (auto& page : event.at("pages")) {
      const auto image = page.emplace("image", Json::object()).first;
      image->update(Json{{"direction", magic_enum::enum_integer(direction)}});
    }

    const auto& records = current.get_ref<const Json::array_t&>();
    std::vector<MapEventLinks::Source> sources(2);
    auto& local = sources.front();
    local.mapId = mapId;
    auto& incoming = sources.back();
    incoming.mapId = mapId;
    incoming.eventIds.emplace(original, slot);
    const bool shift = std::cmp_less(slot, records.size()) && !records.at(slot).is_null();
    for (std::size_t index = 1; index < records.size(); ++index) {
      const auto& record = records.at(index);
      if (record.is_null()) {
        continue;
      }

      if (!record.is_object() || (shift && std::cmp_greater_equal(index, limit))) {
        return {};
      }

      const int id = static_cast<int>(index);
      local.eventIds.emplace(id, id);
    }

    EventInsertion change;
    const auto remap = [&](Json& record) {
      const auto issues = MapEventLinks::remap(record, mapId, mapId, sources);
      change.issues.insert(change.issues.end(), issues.begin(), issues.end());
    };

    const auto targetSlot = static_cast<std::size_t>(slot);
    if (shift) {
      auto shifted = records;
      const auto occupied = [](const Json& record) {
        return !record.is_null();
      };

      const auto reindex = [&local](Json& record, int id) {
        const int previous = id - 1;
        local.eventIds.at(previous) = id;
        record.update(Json{{"id", id}});
        const auto name = record.find("name");
        if (name != record.end() && name->is_string() && automaticEventName(name->get_ref<const std::string&>(), previous)) {
          *name = std::format("EV{:03}", id);
        }
      };

      if (!insertEvent(shifted, slot, std::move(event), occupied, reindex)) {
        return {};
      }

      change.size = shifted.size();
      change.inserted = std::move(shifted.at(targetSlot));
      for (std::size_t index = 1; index < shifted.size(); ++index) {
        if (index == targetSlot) {
          continue;
        }

        auto& record = shifted.at(index);
        if (!record.is_null()) {
          remap(record);
        }

        if (index >= records.size() || record != records.at(index)) {
          change.related.push_back({.id = static_cast<int>(index), .record = std::move(record)});
        }
      }
    } else {
      change.size = std::max(records.size(), targetSlot + 1);
      change.inserted = std::move(event);
    }

    // Resolve self-references against the template while keeping the displaced
    // destination occupied for commands that refer to a previously empty slot.
    if (original > 0) {
      const auto [target, added] = local.eventIds.try_emplace(original, slot);
      if (!added) {
        std::swap(target->second, incoming.eventIds.at(original));
      }
    }

    remap(change.inserted);
    return change;
  }
};
} // namespace rpgm::mapData
