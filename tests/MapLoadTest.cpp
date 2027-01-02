#include "Database/DatabaseDocuments.hpp"
#include "Database/JsonTransaction.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {
bool importedMap() {
  using Json = nlohmann::ordered_json;
  editor::Project project;
  project.data = "data";
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
  const Json sets = Json::array({nullptr, Json{{"id", 1}, {"name", "Outside"}, {"tilesetNames", std::vector<std::string>(9)}, {"flags", Json::array()}}});
  project.documents->publish(project.data / "Tilesets.json", std::make_shared<rpgm::JsonTransaction>(sets, sets.dump()));

  const editor::MapEntry entry{.id = 1, .name = "Imported"};
  editor::MapState canvas;
  project.tileSize = canvas.tiles.tileSize;
  Json map = {{"width", 270}, {"height", 110}, {"tilesetId", 1}, {"data", std::vector<int>(270UZ * 110 * 6)}, {"custom", 42}};
  const auto accepted = [&] {
    return !canvas.load(project, entry, false, &map).hasErrors();
  };
  if (!accepted() || canvas.updated() != map || canvas.isModified() || !editor::MapOperations::valid(map)) {
    return false;
  }

  const Json first = {{"id", 1}, {"x", 269}, {"y", 109}, {"pages", Json::array()}};
  if (!canvas.editEvent(1, first) || !canvas.isModified() || canvas.updated().at("events") != Json::array({nullptr, first})) {
    return false;
  }

  if (canvas.undoEvent() != 1 || canvas.isModified() || canvas.updated() != map) {
    return false;
  }

  map.emplace("events", nullptr);
  if (accepted() || editor::MapOperations::valid(map)) {
    return false;
  }

  map.erase("events");
  map.at("height") = 256;
  map.at("data") = std::vector<int>(270UZ * 256 * 6);
  return !accepted() && !editor::MapOperations::valid(map);
}
} // namespace

int main(int argc, char* const* argv) {
  if (argc == 1) {
    return importedMap() ? 0 : 1;
  }

  if (argc != 2) {
    return 2;
  }

  editor::Project project;
  const auto opened = project.open(std::filesystem::path(argv[1]));
  if (opened.hasErrors()) {
    std::cerr << opened.lastError() << '\n';
    return 1;
  }

  editor::MapTreeDocument tree;
  if (!tree.open(project)) {
    std::cerr << tree.error() << '\n';
    return 1;
  }

  editor::MapState canvas;
  std::size_t loaded{};
  for (const auto& map : project.maps) {
    const bool selected = tree.load(canvas, map.id);
    std::cout << "Map " << map.id << " tree=" << (selected ? "ok" : tree.error());
    editor::MapState initial;
    const auto status = initial.load(project, map);
    std::cout << " direct=";
    if (status.hasErrors()) {
      std::cout << status.lastError();
    } else {
      std::cout << "ok";
    }

    const bool valid = selected && editor::MapOperations::valid(canvas.source());
    std::cout << " operations=" << (valid ? "ok" : "failed");
    if (valid && !status.hasErrors() && canvas.entry.id == map.id && &canvas.source() == &initial.source() && &canvas.eventRecords() == &initial.eventRecords() &&
        canvas.updated() == canvas.source() && !canvas.isModified()) {
      ++loaded;
      std::cout << " unchanged";
    }

    std::cout << '\n';
  }

  std::cout << "Loaded " << loaded << " of " << project.maps.size() << '\n';
  return loaded == project.maps.size() && loaded != 0 ? 0 : 1;
}
