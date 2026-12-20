#pragma once

#include "Database/ProjectFiles.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <expected>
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
};

struct Project {
  fs::path data;
  std::string title;
  int tileSize;
  std::vector<MapEntry> maps;
  Json sets;

  std::expected<void, std::string> open(fs::path path) {
    std::error_code ec;
    if (fs::is_regular_file(path, ec)) {
      if (!ProjectFiles::readVersion(path))
        return std::unexpected("Unsupported project version");
      path = path.parent_path();
    }

    data = path / "data";
    const auto system = readFile(data / "System.json");
    if (!system.contains("gameTitle") || !system["gameTitle"].is_string() || (system.contains("tileSize") && !system["tileSize"].is_number_integer()))
      return std::unexpected("Invalid System.json");
    title = system["gameTitle"].get<std::string>();
    tileSize = system.value("tileSize", 48);
    if (tileSize <= 0)
      return std::unexpected("Invalid tile size");
    sets = readFile(data / "Tilesets.json");
    maps.clear();
    auto info = readFile(data / "MapInfos.json");
    if (!sets.is_array() || !info.is_array())
      return std::unexpected("Invalid map index or tileset database");
    for (auto& item : info) {
      if (item.is_null())
        continue;
      if (!item.is_object() || !item["id"].is_number_integer() || !item["name"].is_string())
        return std::unexpected("Invalid map record");
      if (item.is_object())
        maps.push_back({item.at("id"), item.at("name")});
    }
    if (maps.empty())
      return std::unexpected("The project contains no maps");
    ResourceManager::instance()->setBasepath(path.string());
    return {};
  }
};

struct MapState {
  MapDocument document;
  MapTiles tiles;
  fs::path path;
  Json source;
  std::vector<int> ids;
  std::vector<glacier::Vec2> points;
  std::vector<int> layers;
  MapEntry entry;
  std::string tileset;

  std::expected<void, std::string> load(const Project& project, const MapEntry& map) {
    entry = map;
    path = project.data / std::format("Map{:03}.json", map.id);
    source = readFile(path);
    if (!source.is_object() || !source["width"].is_number_integer() || !source["height"].is_number_integer() || !source["tilesetId"].is_number_integer() || !source["events"].is_array() ||
        !source["data"].is_array())
      return std::unexpected("Invalid map file");
    for (const auto& cell : source["data"])
      if (!cell.is_number_integer() || cell < 0 || cell > 65535)
        return std::unexpected("Invalid tile");
    const int w = source.at("width"), h = source.at("height");
    if (w < 1 || h < 1 || w > 256 || h > 256 || source.at("data").size() != 6 * w * h)
      return std::unexpected("Invalid map dimensions");
    layers = source.at("data").get<std::vector<int>>();
    document.reset(w, h, MapDocument::Layer(layers.begin() + 5 * w * h, layers.end()));
    const auto& events = source.at("events");
    for (size_t i = 0; i < events.size(); ++i) {
      if (!events[i].is_object())
        continue;
      const auto& event = events[i];
      if (!event.contains("x") || !event.contains("y") || !event["x"].is_number_integer() || !event["y"].is_number_integer() || (event.contains("name") && !event["name"].is_string()))
        return std::unexpected("Invalid event");
      ids.push_back(int(i));
      points.push_back({events[i].at("x").get<float>(), events[i].at("y").get<float>()});
    }
    const auto id = source["tilesetId"].get<size_t>();
    if (id >= project.sets.size())
      return std::unexpected("Invalid tileset index");
    const auto& set = project.sets[id];
    if (!set.contains("name") || !set["name"].is_string() || !set.contains("tilesetNames") || !set["tilesetNames"].is_array() || set["tilesetNames"].size() != 9)
      return std::unexpected("Invalid tileset");
    for (const auto& sheet : set["tilesetNames"])
      if (!sheet.is_string())
        return std::unexpected("Invalid tileset sheet");
    tileset = set.at("name");
    tiles.tileSize = project.tileSize;
    for (size_t i = 0; i < tiles.images.size(); ++i) {
      const std::string name = set.at("tilesetNames").at(i);
      if (!name.empty() && name.find_first_of("/\\") == std::string::npos) {
        tiles.images[i] = ResourceManager::instance()->loadTilesetImage(name);
      }
    }
    return {};
  }

  Json updated() const {
    auto result = source;
    for (size_t i = 0; i < ids.size(); ++i) {
      auto& event = result["events"][ids[i]];
      event["x"] = int(points[i].x);
      event["y"] = int(points[i].y);
    }
    for (int i = 0; i < document.count; ++i)
      result["data"][5 * document.count + i] = document.cells()[i];
    return result;
  }

  std::expected<void, std::string> save() {
    if (readFile(path) != source)
      return std::unexpected("Map changed on disk. Reload before saving.");
    auto next = updated();
    auto temp = path;
    temp += ".ore.tmp";
    std::ofstream file(temp, std::ios::binary);
    file << next.dump();
    file.close();
    if (!file)
      return std::unexpected("Cannot write " + temp.string());
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec)
      return std::unexpected(ec.message());
    source = std::move(next);
    return {};
  }
};
} // namespace editor
