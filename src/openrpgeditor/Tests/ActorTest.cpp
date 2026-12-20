#include "Database/ActorDocument.hpp"
#include <fstream>
#include <nlohmann/json.hpp>

int main(int argc, char** argv) {
  if (argc != 2)
    return 1;
  const std::filesystem::path path(argv[1]);
  const auto source = R"([null,{"name":"Hero","classId":1,"initialLevel":3,"equips":[1,2,3],"custom":{"active":true}},null,{"name":"Mage","classId":2,"initialLevel":1}])";
  std::ofstream(path) << source;
  ProjectFiles::ActorDocument data;
  if (!data.load(path) || data.records().size() != 2 || data.records()[1].index != 3 || data.isModified())
    return 2;
  auto actor = data.records()[0];
  actor.maxLevel = 2;
  if (data.update(0, actor) || data.canUndo())
    return 3;
  actor.maxLevel = 10;
  actor.profile = "A hero\nfrom the north";
  actor.name = "Héroïne";
  actor.classId = 2;
  if (!data.update(0, actor) || !data.isModified() || data.undo() != 0 || data.isModified() || data.undo(true) != 0 || !data.save() || data.isModified())
    return 4;
  std::ifstream input(path);
  const auto result = nlohmann::json::parse(input, nullptr, false);
  input.close();
  if (!result.is_array() || result.size() != 4 || !result[0].is_null() || !result[2].is_null() || result[1].contains("nickname") || result[1]["equips"].size() != 3 ||
      result[1]["custom"]["active"] != true || result[1]["profile"] != actor.profile || result[3].size() != 3)
    return 5;
  if (data.undo() != 0 || !data.isModified())
    return 6;
  std::ofstream(path) << "external";
  if (data.save() || data.error().empty() || !data.isModified() || data.load(path) || !data.canRedo())
    return 7;
  std::ifstream changed(path);
  std::string bytes;
  changed >> bytes;
  if (bytes != "external")
    return 8;
  data.discard();
  return data.canRedo() || data.canUndo() || data.isModified() || data.records()[0] != actor ? 9 : 0;
}
