#include "Editor/Project/Project.hpp"
#include <iostream>

int main(int argc, char** argv) {
  if (argc != 2)
    return 2;
  using namespace editor;
  const fs::path root = argv[1];
  auto data = root / "data";
  fs::create_directories(data);
  std::ofstream(root / "Game.rpgproject") << "RPGMV 1.6.2";
  std::ofstream(data / "System.json") << R"({"gameTitle":"Port test"})";
  std::ofstream(data / "MapInfos.json") << R"([null,{"id":2,"name":"Village"}])";
  std::ofstream(data / "Tilesets.json") << R"([null,{"name":"World","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  auto file = data / "Map002.json";
  Json map = {{"width", 3}, {"height", 2}, {"tilesetId", 1}, {"data", std::vector<int>(36)}, {"extra", "preserve"}, {"events", Json::parse(R"([null,null,{"id":2,"x":1,"y":0,"pages":[]}])")}};
  std::ofstream(file) << map;
  Project project;
  MapState state;
  if (!project.open(root / "Game.rpgproject") || !state.load(project, project.maps.front()))
    return 7;
  state.document.begin(5, MapDocument::Tool::Pencil, 12);
  state.document.commit();
  state.document.undo();
  if (state.updated() != map)
    return 3;
  state.document.redo();
  state.points.at(0) = {2, 1};
  if (!state.save())
    return 8;
  map["data"][35] = 12;
  map["events"][2]["x"] = 2;
  map["events"][2]["y"] = 1;
  if (readFile(file) != map)
    return 4;
  map["extra"] = "external";
  std::ofstream(file) << map;
  if (state.save() || readFile(file) != map)
    return 5;
  std::ofstream(file) << "{bad";
  MapState broken;
  if (broken.load(project, project.maps.front()))
    return 9;
  std::ofstream(file) << map;
  return 0;
}
