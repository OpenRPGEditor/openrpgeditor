#pragma once

#include "Database/ProjectFiles.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>

namespace editor {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

inline Json readFile(const fs::path& file) {
  std::ifstream stream(file);
  if (!stream)
    throw std::runtime_error("Cannot open " + file.string());
  return Json::parse(stream);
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

  explicit Project(fs::path path) {
    if (fs::is_regular_file(path)) {
      if (!ProjectFiles::readVersion(path))
        throw std::runtime_error("Unsupported project version");
      path = path.parent_path();
    }
    ResourceManager::instance()->setBasepath(path.string());
    data = path / "data";
    const auto system = readFile(data / "System.json");
    title = system.at("gameTitle");
    tileSize = system.value("tileSize", 48);
    if (tileSize <= 0)
      throw std::runtime_error("Invalid tile size");
    sets = readFile(data / "Tilesets.json");
    for (const auto& item : readFile(data / "MapInfos.json")) {
      if (item.is_object())
        maps.push_back({item.at("id"), item.at("name")});
    }
    if (maps.empty())
      throw std::runtime_error("The project contains no maps");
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

  MapState(const Project& project, const MapEntry& map)
  : entry(map) {
    path = project.data / std::format("Map{:03}.json", map.id);
    source = readFile(path);
    const int w = source.at("width"), h = source.at("height");
    if (w < 1 || h < 1 || w > 256 || h > 256 || source.at("data").size() != 6 * w * h)
      throw std::runtime_error("Invalid map dimensions");
    layers = source.at("data").get<std::vector<int>>();
    document.reset(w, h, MapDocument::Layer(layers.begin() + 5 * w * h, layers.end()));
    const auto& events = source.at("events");
    for (size_t i = 0; i < events.size(); ++i) {
      if (!events[i].is_object())
        continue;
      ids.push_back(int(i));
      points.push_back({events[i].at("x").get<float>(), events[i].at("y").get<float>()});
    }
    const auto& set = project.sets.at(source.at("tilesetId").get<size_t>());
    tileset = set.at("name");
    tiles.tileSize = project.tileSize;
    for (size_t i = 0; i < tiles.images.size(); ++i) {
      const std::string name = set.at("tilesetNames").at(i);
      if (!name.empty() && name.find_first_of("/\\") == std::string::npos) {
        tiles.images[i] = ResourceManager::instance()->loadTilesetImage(name);
      }
    }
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

  void save() {
    if (readFile(path) != source)
      throw std::runtime_error("Map changed on disk. Reload before saving.");
    auto next = updated();
    auto temp = path;
    temp += ".ore.tmp";
    std::ofstream file(temp, std::ios::binary);
    file << next.dump();
    file.close();
    if (!file)
      throw std::runtime_error("Cannot write " + temp.string());
    fs::rename(temp, path);
    source = std::move(next);
  }
};
} // namespace editor
