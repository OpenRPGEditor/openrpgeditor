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
  if (data.canRedo() || data.canUndo() || data.isModified() || data.records()[0] != actor)
    return 9;

  using Json = nlohmann::ordered_json;
  auto transfer = data.copy(0);
  if (!transfer.is_array() || transfer.size() != 1 || transfer[0]["name"] != actor.name || transfer[0]["id"] != 1 || transfer[0]["custom"]["active"] != true)
    return 10;
  if (!data.paste(0, transfer) || data.isModified() || data.canUndo())
    return 20;
  if (!data.paste(1, transfer) || data.records()[1].index != 3 || data.copy(1)[0]["id"] != 3 || data.undo() != 1 || data.isModified())
    return 11;

  const auto second = transfer.front();
  transfer.push_back(second);
  // A sparse database must not paste across a missing slot.
  if (data.paste(0, transfer) || data.paste(1, transfer) || data.canUndo() || !data.canRedo())
    return 12;
  std::ofstream(path) << R"([null,{"id":1,"name":"A","classId":1,"initialLevel":1},{"id":2,"name":"B","classId":1,"initialLevel":1,"local":42}])";
  if (!data.load(path))
    return 13;
  const auto original = data.copy(1);
  transfer[1]["name"] = "Guest";
  transfer[1]["traits"] = Json::array({{{"code", 11}, {"dataId", 2}, {"value", 0.5}}});
  for (const auto& invalid : {Json{{"classId", 0}}, Json{{"initialLevel", 11}}, Json{{"maxLevel", "99"}}, Json{{"id", -1}}, Json{{"faceIndex", 8}}, Json{{"note", false}},
                              Json{{"equips", Json::array({-1})}}, Json{{"traits", Json::array({nullptr})}}, Json{{"classId", UINT64_MAX}}}) {
    auto broken = transfer;
    broken[1].update(invalid);
    if (data.paste(0, broken) || data.canUndo() || data.isModified() || data.copy(1) != original)
      return 14;
  }
  if (data.paste(0, Json::array()) || data.paste(0, transfer[0]) || data.paste(0, Json::array({nullptr})) || !data.copy(2).is_null() || data.clear(2))
    return 15;
  if (!data.paste(0, transfer) || !data.save() || data.isModified())
    return 16;
  transfer[1]["id"] = 2;
  ProjectFiles::ActorDocument reloaded;
  if (!reloaded.load(path) || reloaded.copy(0)[0] != transfer[0] || reloaded.copy(1)[0] != transfer[1])
    return 17;
  if (data.undo() != 0 || data.canUndo() || !data.isModified() || data.copy(1) != original || data.records()[0].name != "A")
    return 18;
  if (data.undo(true) != 0 || data.isModified() || !data.clear(1) || !data.records()[1].name.empty() || data.copy(1)[0].contains("custom") || data.undo() != 1 || data.isModified())
    return 19;
  return 0;
}
