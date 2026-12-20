#include "Editor/Project/Project.hpp"
#include <iostream>
#include "Utils/Log.hpp"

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
  int calls = 0;
  rpgm::setLogHook([&](rpgm::LogLevel level, std::string_view message) {
    if (level == rpgm::LogLevel::Warning && message == "Map 2")
      ++calls;
    rpgm::setLogHook({});
  });
  RPGM_WARN("Map {}", 2);
  RPGM_WARN("Map {}", 2);
  if (calls != 1)
    return 10;
  Project project;
  const auto index = readFile(data / "MapInfos.json");
  std::ofstream(data / "MapInfos.json") << R"([null,42,{},{"id":2,"name":"Village"}])";
  const auto errors = project.open(root);
  if (!errors.hasErrors() || errors.entries().size() != 2)
    return 11;
  std::ofstream(data / "MapInfos.json") << index;
  MapState state;
  if (project.open(root / "Game.rpgproject").hasErrors() || state.load(project, project.maps.front()).hasErrors())
    return 7;
  state.document.begin(5, MapDocument::Tool::Pencil, 12);
  state.document.commit();
  state.document.undo();
  if (state.updated() != map)
    return 3;
  state.document.redo();
  if (state.actors.size() != 1 || !state.actors[0].occupies(1, 0))
    return 12;
  auto& actor = state.actors.front();
  actor.x = 2;
  actor.y = 1;
  actor.through = true;
  if (actor.occupies(2, 1) || actor.order() >= rpgm::EventState{3, 2, 1}.order())
    return 13;
  if (state.save().hasErrors())
    return 8;
  map["data"][35] = 12;
  map["events"][2]["x"] = 2;
  map["events"][2]["y"] = 1;
  if (readFile(file) != map)
    return 4;
  map["extra"] = "external";
  std::ofstream(file) << map;
  if (!state.save().hasErrors() || readFile(file) != map)
    return 5;
  std::ofstream(file) << "{bad";
  MapState broken;
  if (!broken.load(project, project.maps.front()).hasErrors())
    return 9;
  std::ofstream(file) << map;
  return 0;
}
