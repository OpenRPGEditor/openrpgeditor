#pragma once

#include "Database/JsonInteger.hpp"
#include "Database/MapData.hpp"
#include <nlohmann/json.hpp>

namespace rpgm::mapData {
[[nodiscard]] inline int tilesetId(const Json& map) {
  const auto field = map.find("tilesetId");
  return field != map.end() && fitsInt(*field) ? field->get<int>() : 0;
}

[[nodiscard]] inline bool validProperties(const Json& map) {
  if (tilesetId(map) <= 0) {
    return false;
  }

  for (const auto* key : {"note", "displayName", "battleback1Name", "battleback2Name", "parallaxName"}) {
    if (const auto value = map.find(key); value != map.end() && !value->is_string()) {
      return false;
    }
  }

  for (const auto* key : {"autoplayBgm", "autoplayBgs", "disableDashing", "parallaxLoopX", "parallaxLoopY", "parallaxShow", "specifyBattleback"}) {
    if (const auto value = map.find(key); value != map.end() && !value->is_boolean()) {
      return false;
    }
  }

  for (const auto* key : {"bgm", "bgs"}) {
    if (const auto value = map.find(key); value != map.end() && !value->is_object()) {
      return false;
    }
  }

  const auto encounters = map.find("encounterList");
  return encounters == map.end() || encounters->is_array();
}
} // namespace rpgm::mapData
