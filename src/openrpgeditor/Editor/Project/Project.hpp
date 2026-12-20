#pragma once

#include "Database/ProjectFiles.hpp"
#include "Database/EventState.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Logging/Log.hpp"
#include "glacier/core/SpdlogSink.hpp"
#include <cmath>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>

namespace editor {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

inline Json readFile(const fs::path& file) {
  std::ifstream stream(file);
  return stream ? Json::parse(stream, nullptr, false) : Json{};
}

struct MapEntry {
  int id;
  std::string name;
  int parentId{};
  int order{};
  float scrollX{};
  float scrollY{};
};

struct Project {
  fs::path data;
  std::string title;
  int tileSize;
  std::vector<MapEntry> maps;
  Json sets;

  glacier::DiagnosticBag open(fs::path path) {
    glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
    std::error_code ec;
    if (fs::is_regular_file(path, ec)) {
      if (!ProjectFiles::readVersion(path)) {
        diagnostics.error("Unsupported project version");
        return diagnostics;
      }
      path = path.parent_path();
    }

    data = path / "data";
    const auto system = readFile(data / "System.json");
    if (!system.contains("gameTitle") || !system["gameTitle"].is_string() || (system.contains("tileSize") && !system["tileSize"].is_number_integer())) {
      diagnostics.error("Invalid System.json");
      return diagnostics;
    }
    title = system["gameTitle"].get<std::string>();
    tileSize = system.value("tileSize", 48);
    if (tileSize <= 0) {
      diagnostics.error("Invalid tile size");
      return diagnostics;
    }
    sets = readFile(data / "Tilesets.json");
    maps.clear();
    auto info = readFile(data / "MapInfos.json");
    if (!sets.is_array() || !info.is_array()) {
      diagnostics.error("Invalid map index or tileset database");
      return diagnostics;
    }
    for (auto [index, item] : info.items()) {
      if (item.is_null())
        continue;
      if (!item.is_object() || !item["id"].is_number_integer() || !item["name"].is_string()) {
        diagnostics.error("Invalid record at MapInfos.json index {}", index);
        continue;
      }
      const auto integer = [&](const char* key) { return item.contains(key) && item[key].is_number_integer() ? item[key].get<int>() : 0; };
      const auto offset = [&](const char* key) { return item.contains(key) && item[key].is_number() ? std::round(item[key].get<float>()) : 0.f; };
      maps.push_back({item.at("id"), item.at("name"), integer("parentId"), integer("order"), offset("scrollX"), offset("scrollY")});
    }
    if (maps.empty()) {
      diagnostics.error("The project contains no maps");
      return diagnostics;
    }
    if (diagnostics.hasErrors())
      return diagnostics;
    ResourceManager::instance()->setBasepath(path.string());
    return diagnostics;
  }
};

struct MapState {
  MapDocument document;
  MapTiles tiles;
  fs::path path;
  Json source;
  std::vector<rpgm::EventState> actors;
  std::vector<int> layers;
  MapEntry entry;
  std::string tileset;

  glacier::DiagnosticBag load(const Project& project, const MapEntry& map) {
    glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
    entry = map;
    path = project.data / std::format("Map{:03}.json", map.id);
    source = readFile(path);
    if (!source.is_object() || !source["width"].is_number_integer() || !source["height"].is_number_integer() || !source["tilesetId"].is_number_integer() || !source["events"].is_array() ||
        !source["data"].is_array()) {
      diagnostics.error("Invalid map file {}", path.string());
      return diagnostics;
    }
    for (const auto& cell : source["data"])
      if (!cell.is_number_integer() || cell < 0 || cell > 65535) {
        diagnostics.error("Invalid tile");
        return diagnostics;
      }
    const int w = source.at("width"), h = source.at("height");
    if (w < 1 || h < 1 || w > 256 || h > 256 || source.at("data").size() != 6 * w * h) {
      diagnostics.error("Invalid map dimensions");
      return diagnostics;
    }
    layers = source.at("data").get<std::vector<int>>();
    document.reset(w, h, MapDocument::Layer(layers.begin() + 5 * w * h, layers.end()));
    actors.clear();
    const auto& events = source.at("events");
    for (size_t i = 0; i < events.size(); ++i) {
      if (!events[i].is_object())
        continue;
      const auto& event = events[i];
      if (!event.contains("x") || !event.contains("y") || !event["x"].is_number_integer() || !event["y"].is_number_integer() || (event.contains("name") && !event["name"].is_string())) {
        diagnostics.error("Invalid event");
        return diagnostics;
      }
      rpgm::EventState actor{int(i), event["x"].get<int>(), event["y"].get<int>()};
      if (event.contains("pages") && event["pages"].is_array() && !event["pages"].empty()) {
        const auto& page = event["pages"].front();
        if (page.contains("priorityType") && page["priorityType"].is_number_integer())
          actor.priority = page["priorityType"].get<int>();
        if (page.contains("through") && page["through"].is_boolean())
          actor.through = page["through"].get<bool>();
      }
      actors.push_back(actor);
    }
    const auto id = source["tilesetId"].get<size_t>();
    if (id >= project.sets.size()) {
      diagnostics.error("Invalid tileset index");
      return diagnostics;
    }
    const auto& set = project.sets[id];
    if (!set.contains("name") || !set["name"].is_string() || !set.contains("tilesetNames") || !set["tilesetNames"].is_array() || set["tilesetNames"].size() != 9) {
      diagnostics.error("Invalid tileset");
      return diagnostics;
    }
    for (const auto& sheet : set["tilesetNames"])
      if (!sheet.is_string()) {
        diagnostics.error("Invalid tileset sheet");
        return diagnostics;
      }
    tileset = set.at("name");
    tiles.tileSize = project.tileSize;
    tiles.flags.clear();
    if (set.contains("flags") && set["flags"].is_array()) {
      for (const auto& flag : set["flags"])
        tiles.flags.push_back(flag.is_number_integer() ? flag.get<unsigned>() : 0);
    }
    for (size_t i = 0; i < tiles.images.size(); ++i) {
      const std::string name = set.at("tilesetNames").at(i);
      if (!name.empty() && name.find_first_of("/\\") == std::string::npos) {
        tiles.images[i] = ResourceManager::instance()->loadTilesetImage(name);
      }
    }
    return diagnostics;
  }

  Json updated() const {
    auto result = source;
    for (const auto& actor : actors) {
      auto& event = result["events"][actor.id];
      event["x"] = actor.x;
      event["y"] = actor.y;
    }
    for (int i = 0; i < document.count; ++i)
      result["data"][5 * document.count + i] = document.cells()[i];
    return result;
  }

  glacier::DiagnosticBag save() {
    glacier::DiagnosticBag diagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
    if (readFile(path) != source) {
      diagnostics.error("Map changed on disk. Reload before saving.");
      return diagnostics;
    }
    auto next = updated();
    auto temp = path;
    temp += ".ore.tmp";
    std::ofstream file(temp, std::ios::binary);
    file << next.dump();
    file.close();
    if (!file) {
      diagnostics.error("Cannot write {}", temp.string());
      return diagnostics;
    }
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec) {
      diagnostics.error("{}", ec.message());
      return diagnostics;
    }
    source = std::move(next);
    return diagnostics;
  }
};
} // namespace editor
