#include "Editor/Database/ActorController.hpp"

#include <filesystem>
#include <fstream>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

// NOLINTNEXTLINE(misc-const-correctness) The portable main signature requires char**.
int main(int argc, char** argv) {
  if (argc != 2) {
    return 1;
  }

  const fs::path file(argv[1]);
  std::ofstream(file) << R"([null,{"name":"Hero","classId":1,"initialLevel":3},null,{"name":"Mage","classId":2,"initialLevel":1,"traits":[{"code":11,"dataId":1,"value":1}]}])";
  editor::ActorController actors;
  if (!actors.load(file, false) || actors.count() != 2 || actors.indexOf(3) != 1 || !actors.hasTraitReference(3, 0) || actors.hasTraitReference(2, 0)) {
    return 2;
  }

  if (!actors.filter("0003", false) || actors.count() != 1 || actors.row() != 1 || actors.selection() != 0 || actors.label(0) != "0003: Mage") {
    return 3;
  }

  auto actor = actors.current();
  actor.name = "Sorcerer";
  if (!actors.update(actor) || actors.label(0) != "0003: Sorcerer*" || !actors.undo(false) || actors.current().name != "Mage" || !actors.undo(true)) {
    return 4;
  }

  const auto missing = file / "missing.json";
  if (actors.load(missing, true) || actors.row() != 1 || actors.current().name != "Sorcerer" || !actors.save() || actors.label(0) != "0003: Sorcerer") {
    return 5;
  }

  if (!actors.filter("0003", true) || actors.row() != -1 || actors.select(0) || actors.clear() || !actors.filter("", true) || actors.row() != 1) {
    return 6;
  }

  if (!actors.filter("sOrCeReR", true) || actors.count() != 1 || actors.current().index != 3 || !actors.filter("", true) || actors.selection() != 1) {
    return 11;
  }

  const auto copied = actors.copy();
  if (!actors.select(0) || !actors.paste(copied) || actors.current().index != 1 || actors.current().name != "Sorcerer") {
    return 7;
  }

  actors.discard();
  if (actors.current().name != "Hero" || !actors.select(1) || !actors.setMaximum(1) || actors.row() != 0 || !actors.undo(false) || actors.current().index != 3) {
    return 8;
  }

  using Json = editor::ActorController::Json;
  auto classes = Json::parse(R"([null,{"traits":[{"code":51,"dataId":2},{"code":52,"dataId":4}]}])");
  const auto weapons = Json::parse(R"([null,{"name":"Sword","wtypeId":2},null,{"name":"Bow","wtypeId":3}])");
  const auto armors = Json::parse(R"([null,{"name":"Shield","etypeId":2,"atypeId":4},{"name":"Helm","etypeId":3,"atypeId":4}])");
  actors.setCatalogueProvider([&](std::string_view key) -> const Json* {
    if (key == "weapons") {
      return &weapons;
    }

    if (key == "armors") {
      return &armors;
    }

    return key == "classes" ? &classes : nullptr;
  });

  using Graphic = editor::ActorController::Document::Graphic;
  if (!actors.beginImage(Graphic::Face) || !actors.select(0) || !actors.select(1) || actors.acceptImage("Stale", 6, {})) {
    return 22;
  }

  if (!actors.beginImage(Graphic::Face)) {
    return 23;
  }

  actors.cancelImage();
  if (actors.acceptImage("Canceled", 3, {}) || !actors.beginImage(Graphic::Battler) || !actors.acceptImage("Knight", 6, {}) || actors.acceptImage("Repeated", 0, {}) ||
      actors.current().image(Graphic::Battler) != "Knight" || !actors.undo(false)) {
    return 24;
  }

  if (!actors.filter("Sorcerer", true) || !actors.beginImage(Graphic::Character) || !actors.acceptImage("Party", 2, {{"characterIndex", 7}})) {
    return 25;
  }

  const auto request = actors.beginImage(Graphic::Character);
  if (!request || request->actor != 3 || request->name != "Party" || request->index != 7 || request->character().at("characterIndex") != 7) {
    return 26;
  }

  if (!actors.setImage(Graphic::Character, "Other", 7) || actors.acceptImage("Late", 0, {}) || !actors.undo(false) || !actors.undo(false) || !actors.filter("", false)) {
    return 27;
  }

  if (!actors.beginImage(Graphic::Face) || !actors.setImage(Graphic::Battler, "Knight", 0) || !actors.acceptImage("Portrait", 5, {}) || actors.current().imageIndex(Graphic::Face) != 5 ||
      actors.current().image(Graphic::Battler) != "Knight" || !actors.undo(false) || !actors.undo(false)) {
    return 28;
  }

  constexpr int slots = 3;
  if (!actors.select(0) || actors.beginEquipment(-1, slots) || actors.beginEquipment(slots, slots)) {
    return 12;
  }

  const auto weapon = actors.beginEquipment(0, slots);
  if (!weapon || weapon->items.size() != 1 || weapon->items.at(1) != "Sword" || actors.acceptEquipment(3, slots)) {
    return 13;
  }

  const auto shield = actors.beginEquipment(1, slots);
  if (!shield || shield->items.size() != 1 || shield->items.at(1) != "Shield" || actors.acceptEquipment(2, slots)) {
    return 14;
  }

  if (!actors.beginEquipment(1, slots)) {
    return 15;
  }

  auto& traits = classes.at(1).at("traits");
  traits.push_back({{"code", 55}, {"dataId", 1}});
  if (actors.acceptEquipment(1, slots) || actors.document().isModified()) {
    return 16;
  }

  const auto dual = actors.beginEquipment(1, slots);
  if (!dual || dual->items != weapon->items || !actors.acceptEquipment(1, slots) || actors.acceptEquipment(0, slots)) {
    return 17;
  }

  const auto equipped = actors.equipmentSlots(slots);
  if (equipped.size() != slots || equipped.at(1).name != "Sword" || equipped.at(1).type != 1 || !actors.beginEquipment(0, slots)) {
    return 18;
  }

  traits.push_back({{"code", 54}, {"dataId", 1}});
  if (actors.acceptEquipment(1, slots)) {
    return 19;
  }

  const auto sealed = actors.beginEquipment(1, slots);
  if (!sealed || !sealed->items.empty() || sealed->selected != 1 || !actors.acceptEquipment(0, slots) || !actors.undo(false) || actors.current().equipment(1) != 1) {
    return 20;
  }

  if (!actors.beginEquipment(1, slots) || !actors.select(1) || !actors.select(0) || actors.acceptEquipment(0, slots)) {
    return 21;
  }

  actors.discard();
  if (&actors.classes() != &classes || actors.load(missing, false) || actors.count() != 0 || actors.row() != -1 || actors.select(0) || !actors.directory().empty()) {
    return 9;
  }

  std::error_code error;
  return fs::remove(file, error) ? 0 : 10;
}
