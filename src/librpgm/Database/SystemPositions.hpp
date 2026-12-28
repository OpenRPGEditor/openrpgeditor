#pragma once

#include "Database/JsonInteger.hpp"
#include "Database/Vehicle.hpp"
#include <array>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <utility>

namespace rpgm {
// The player lives at the System root. Vehicle starts use slots one through three.
class SystemPositions {
  using Json = nlohmann::ordered_json;

public:
  static constexpr std::array VEHICLES{"boat", "ship", "airship"};

  struct Start {
    int mapId{};
    int x{};
    int y{};
  };

  struct Image {
    std::string name;
    int index{};
  };

  struct Change {
    std::string path;
    Json value;
  };

  static constexpr int MAX_CHARACTER_INDEX = 7;

  explicit SystemPositions(const Json& system)
  : m_system(&system) {}

  SystemPositions(Json&&) = delete;

  [[nodiscard]] bool usesMap(int id) const {
    if (id <= 0) {
      return false;
    }

    for (std::size_t slot = 0; slot <= VEHICLES.size(); ++slot) {
      const auto* row = record(slot);
      if (row != nullptr && number(*row, "startMapId") == id) {
        return true;
      }
    }

    return false;
  }

  [[nodiscard]] std::optional<Start> start(std::size_t slot) const {
    const auto* row = record(slot);
    if (row == nullptr) {
      return std::nullopt;
    }

    const auto map = number(*row, "startMapId");
    const auto column = number(*row, "startX");
    const auto rowIndex = number(*row, "startY");
    if (!map || !column || !rowIndex) {
      return std::nullopt;
    }

    return Start{.mapId = *map, .x = *column, .y = *rowIndex};
  }

  [[nodiscard]] std::optional<Change> move(std::size_t slot, Start target) const {
    if (!start(slot) || target.mapId < 0 || target.x < 0 || target.y < 0) {
      return std::nullopt;
    }

    if (target.mapId == 0) {
      target = {};
    }

    return patch(slot, {{"startMapId", target.mapId}, {"startX", target.x}, {"startY", target.y}});
  }

  [[nodiscard]] std::optional<Image> image(std::size_t vehicle) const {
    const auto* row = vehicle < VEHICLES.size() ? record(vehicle + 1) : nullptr;
    if (row == nullptr) {
      return std::nullopt;
    }

    const auto name = row->find("characterName");
    const auto index = number(*row, "characterIndex");
    if ((name != row->end() && !name->is_string()) || !index || *index > MAX_CHARACTER_INDEX) {
      return std::nullopt;
    }

    return Image{.name = row->value("characterName", std::string{}), .index = *index};
  }

  [[nodiscard]] std::optional<Change> setImage(std::size_t vehicle, const Image& target) const {
    if (!image(vehicle) || target.index < 0 || target.index > MAX_CHARACTER_INDEX) {
      return std::nullopt;
    }

    return patch(vehicle + 1, {{"characterName", target.name}, {"characterIndex", target.index}});
  }

private:
  [[nodiscard]] static std::optional<int> number(const Json& row, const char* key) {
    const auto value = row.find(key);
    if (value == row.end()) {
      return 0;
    }

    if (!fitsInt(*value) || value->get<int>() < 0) {
      return std::nullopt;
    }

    return value->get<int>();
  }

  [[nodiscard]] const Json* record(std::size_t slot) const {
    if (!m_system->is_object() || slot > VEHICLES.size()) {
      return nullptr;
    }

    if (slot == 0) {
      return m_system;
    }

    const auto entry = m_system->find(VEHICLES.at(slot - 1));
    if (entry == m_system->end()) {
      // Blank projects omit vehicles. Only a committed edit creates a record.
      static const Json defaults = Vehicle{};
      return &defaults;
    }

    return entry->is_object() ? &*entry : nullptr;
  }

  [[nodiscard]] Change patch(std::size_t slot, const Json& fields) const {
    auto row = *record(slot);
    row.update(fields);
    if (slot == 0) {
      return {.path = {}, .value = std::move(row)};
    }

    const auto* key = VEHICLES.at(slot - 1);
    if (m_system->contains(key)) {
      return {.path = std::string("/") + key, .value = std::move(row)};
    }

    auto system = *m_system;
    system.emplace(key, std::move(row));
    return {.path = {}, .value = std::move(system)};
  }

  const Json* m_system;
};
} // namespace rpgm
