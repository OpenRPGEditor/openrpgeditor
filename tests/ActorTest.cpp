#include "Database/ActorDocument.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseSave.hpp"
#include "Database/JsonTransaction.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

namespace {
bool checkStagedActors(const std::filesystem::path& file) {
  using Document = ProjectFiles::ActorDocument;
  using Json = nlohmann::ordered_json;
  const auto folder = file.parent_path();
  Database database(folder.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(folder);
  Document actors;
  if (!actors.load(file) || actors.records().empty()) {
    return false;
  }

  auto hero = actors.records().front();
  hero.name = "Staged";
  rpgm::DatabaseSave batch;
  if (!actors.update(0, hero) || !actors.stage(batch)) {
    return false;
  }

  auto staged = Json::array();
  actors.overlay(staged);
  const int limit = actors.maximum();
  hero.name = "Later";
  if (!actors.update(0, hero) || !actors.setMaximum(limit + 1) || !batch.commit() || !actors.isRecordModified(0) || actors.records().front().name != hero.name) {
    return false;
  }

  const auto cached = database.documents->find(file);
  if (!cached || cached->value() != staged || Json::parse(cached->source(), nullptr, false) != staged || Json::parse(std::ifstream(file), nullptr, false) != staged) {
    return false;
  }

  if (actors.undo() < 0 || !actors.isModified() || actors.undo() != 0 || actors.isModified() || actors.undo(true) != 0 || !actors.isModified()) {
    return false;
  }

  actors.discard();
  if (actors.records().front().name != "Staged" || actors.maximum() != limit || actors.isModified() || actors.canUndo()) {
    return false;
  }

  rpgm::DatabaseSave previous;
  if (!actors.update(0, hero) || !actors.stage(previous) || !actors.load(file, true)) {
    return false;
  }

  hero.name = "Replacement";
  if (!actors.update(0, hero) || !previous.commit() || !actors.isModified() || actors.records().front().name != hero.name || actors.save()) {
    return false;
  }

  rpgm::DatabaseSave detached;
  {
    Document temporary;
    if (!temporary.load(file) || !temporary.update(0, hero) || !temporary.stage(detached)) {
      return false;
    }
  }

  return detached.commit() && actors.load(file) && actors.records().front().name == hero.name && !actors.isModified();
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    return 1;
  }

  const std::filesystem::path path(argv[1]);
  const auto source = R"([null,{"name":"Hero","classId":1,"initialLevel":3,"equips":[1,2,3],"custom":{"active":true}},null,{"name":"Mage","classId":2,"initialLevel":1}])";
  std::ofstream(path) << source;
  ProjectFiles::ActorDocument data;
  if (!data.load(path) || data.records().size() != 2 || data.records()[1].index != 3 || data.isModified()) {
    return 2;
  }

  auto actor = data.records()[0];
  actor.maxLevel = 2;
  if (data.update(0, actor) || data.canUndo()) {
    return 3;
  }

  actor.maxLevel = 10;
  actor.profile = "A hero\nfrom the north";
  actor.name = "Héroïne";
  actor.classId = 2;
  if (!data.update(0, actor) || !data.isModified() || data.undo() != 0 || data.isModified() || data.undo(true) != 0 || !data.save() || data.isModified()) {
    return 4;
  }

  std::ifstream input(path);
  const auto result = nlohmann::json::parse(input, nullptr, false);
  input.close();
  if (!result.is_array() || result.size() != 4 || !result[0].is_null() || !result[2].is_null() || result[1].contains("nickname") || result[1]["equips"].size() != 3 ||
      result[1]["custom"]["active"] != true || result[1]["profile"] != actor.profile || result[3].size() != 3) {
    return 5;
  }

  if (data.undo() != 0 || !data.isModified()) {
    return 6;
  }

  std::ofstream(path) << "external";
  if (data.save() || data.error().empty() || !data.isModified() || data.load(path) || !data.canRedo()) {
    return 7;
  }

  std::ifstream changed(path);
  std::string bytes;
  changed >> bytes;
  if (bytes != "external") {
    return 8;
  }

  data.discard();
  if (data.canRedo() || data.canUndo() || data.isModified() || data.records()[0] != actor) {
    return 9;
  }

  using Json = nlohmann::ordered_json;
  auto transfer = data.copy(0);
  if (!transfer.is_array() || transfer.size() != 1 || transfer[0]["name"] != actor.name || transfer[0]["id"] != 1 || transfer[0]["custom"]["active"] != true) {
    return 10;
  }

  if (!data.paste(0, transfer) || data.isModified() || data.canUndo()) {
    return 20;
  }

  if (!data.paste(1, transfer) || data.records()[1].index != 3 || data.copy(1)[0]["id"] != 3 || data.undo() != 1 || data.isModified()) {
    return 11;
  }

  const auto second = transfer.front();
  transfer.push_back(second);
  // A sparse database must not paste across a missing slot.
  if (data.paste(0, transfer) || data.paste(1, transfer) || data.canUndo() || !data.canRedo()) {
    return 12;
  }

  std::ofstream(path) << R"([null,{"id":1,"name":"A","classId":1,"initialLevel":1},{"id":2,"name":"B","classId":1,"initialLevel":1,"local":42}])";
  if (!data.load(path)) {
    return 13;
  }

  const auto original = data.copy(1);
  transfer[1]["name"] = "Guest";
  transfer[1]["traits"] = Json::array({{{"code", 11}, {"dataId", 2}, {"value", 0.5}}});
  for (const auto& invalid : {Json{{"classId", 0}}, Json{{"initialLevel", 11}}, Json{{"maxLevel", "99"}}, Json{{"id", -1}}, Json{{"faceIndex", 8}}, Json{{"note", false}},
                              Json{{"equips", Json::array({-1})}}, Json{{"traits", Json::array({nullptr})}}, Json{{"classId", UINT64_MAX}}}) {
    auto broken = transfer;
    broken[1].update(invalid);
    if (data.paste(0, broken) || data.canUndo() || data.isModified() || data.copy(1) != original) {
      return 14;
    }
  }

  if (data.paste(0, Json::array()) || data.paste(0, transfer[0]) || data.paste(0, Json::array({nullptr})) || !data.copy(2).is_null() || data.clear(2)) {
    return 15;
  }

  if (!data.paste(0, transfer) || !data.save() || data.isModified()) {
    return 16;
  }

  transfer[1]["id"] = 2;
  ProjectFiles::ActorDocument reloaded;
  if (!reloaded.load(path) || reloaded.copy(0)[0] != transfer[0] || reloaded.copy(1)[0] != transfer[1]) {
    return 17;
  }

  if (data.undo() != 0 || data.canUndo() || !data.isModified() || data.copy(1) != original || data.records()[0].name != "A") {
    return 18;
  }

  if (data.undo(true) != 0 || data.isModified() || !data.clear(1) || !data.records()[1].name.empty() || data.copy(1)[0].contains("custom") || data.undo() != 1 || data.isModified()) {
    return 19;
  }

  using enum ProjectFiles::ActorDocument::Graphic;
  const auto before = data.copy(1);
  auto traits = before[0]["traits"];
  traits.push_back({{"code", 55}, {"dataId", 1}, {"value", 1.0}, {"extension", "preserved"}});
  if (data.setImage(1, Face, "Faces", 8) || data.setImage(1, Battler, "Hero", 1) || data.setEquipment(1, 5, 12, 5) || data.setEquipment(1, 0, -1, 5) || data.setTraits(1, Json::array({nullptr})) ||
      data.isModified()) {
    return 21;
  }

  if (!data.setImage(1, Face, "Faces", 7) || !data.setImage(1, Character, "Actors", 3) || !data.setImage(1, Battler, "Hero") || !data.setEquipment(1, 4, 12, 5) || !data.setTraits(1, traits) ||
      !data.isRecordModified(1) || data.isRecordModified(0)) {
    return 22;
  }

  const auto& edited = data.records()[1];
  if (edited.image(Face) != "Faces" || edited.imageIndex(Face) != 7 || edited.imageIndex(Character) != 3 || edited.image(Battler) != "Hero" || edited.equipment(3) != 0 || edited.equipment(4) != 12 ||
      edited.traits() != traits) {
    return 23;
  }

  auto renamed = edited;
  renamed.name = "Hero";
  if (!data.update(1, renamed) || data.copy(1)[0]["custom"] != before[0]["custom"] || data.copy(1)[0]["traits"] != traits) {
    return 24;
  }

  for (int step = 0; step < 6; ++step) {
    if (data.undo() != 1) {
      return 25;
    }
  }

  if (data.isModified() || data.copy(1) != before) {
    return 26;
  }

  for (int step = 0; step < 6; ++step) {
    if (data.undo(true) != 1) {
      return 27;
    }
  }

  if (!data.save() || !reloaded.load(path, true) || reloaded.copy(1) != data.copy(1)) {
    return 28;
  }

  const auto saved = data.copy(1);
  if (data.maximum() != 2 || data.setMaximum(0) || data.setMaximum(-1) || !data.setMaximum(2) || data.isModified()) {
    return 29;
  }

  constexpr int large = 10'001;
  if (!data.setMaximum(large) || data.maximum() != large || data.records().size() != large || !data.isRecordModified(large - 1) || data.isRecordModified(large)) {
    return 30;
  }

  const auto added = data.copy(large - 1);
  if (added.front().at("id") != large || added.front().at("classId") != 1 || added.front().at("maxLevel") != 99 || !added.front().at("traits").is_array()) {
    return 31;
  }

  if (data.undo() < 0 || data.isModified() || data.maximum() != 2 || data.undo(true) < 0 || data.maximum() != large || data.undo() < 0) {
    return 32;
  }

  if (!data.setMaximum(1) || data.canRedo() || !data.save() || !reloaded.load(path, true) || reloaded.maximum() != 1 || data.undo() < 0 || data.copy(1) != saved) {
    return 33;
  }

  if (!data.save() || !reloaded.load(path, true) || reloaded.copy(1) != saved || reloaded.maximum() != 2) {
    return 34;
  }

  // The last slot can be null. Growing must not fill existing holes or reuse their IDs.
  std::ofstream(path) << R"([null,{"name":"A","classId":1,"initialLevel":1,"extra":9},null,null])";
  if (!data.load(path, true) || data.maximum() != 3 || !data.setMaximum(4) || data.records().size() != 2 || data.records().back().index != 4) {
    return 35;
  }

  const auto references = data.referenceRows();
  const Json first{{"id", 1}, {"name", "A"}, {"traits", Json::array()}};
  if (references.size() != 5 || !references.front().is_null() || references.at(1) != first || !references.at(2).is_null() || !references.at(3).is_null() || references.back().at("id") != 4) {
    return 60;
  }

  Json overlay = Json::array();
  data.overlay(overlay);
  if (overlay.size() != 5 || !overlay.front().is_null() || !overlay.at(2).is_null() || !overlay.at(3).is_null() || overlay.at(1).at("extra") != 9 || overlay.back().at("id") != 4) {
    return 36;
  }

  data.discard();
  if (data.referenceRows().size() != 4 || data.maximum() != 3 || data.isModified() || data.canUndo() || !data.setMaximum(1) || !data.isModified() || !data.save()) {
    return 37;
  }

  if (data.undo() < 0 || data.maximum() != 3 || !data.save() || !reloaded.load(path, true) || reloaded.maximum() != 3 || reloaded.records().size() != 1) {
    return 38;
  }

  if (!data.setMaximum(1) || !data.setMaximum(3) || !data.save() || data.undo() < 0 || data.undo() < 0 || !data.save()) {
    return 39;
  }

  if (!reloaded.load(path, true) || reloaded.maximum() != 3 || reloaded.records().size() != 1) {
    return 40;
  }

  if (!checkStagedActors(path)) {
    return 41;
  }

  return 0;
}
