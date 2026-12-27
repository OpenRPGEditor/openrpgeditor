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

  const auto classes = editor::ActorController::Json::array({nullptr, "Draft"});
  actors.setCatalogueProvider([&classes](std::string_view key) {
    return key == "classes" ? &classes : nullptr;
  });
  if (&actors.classes() != &classes || actors.load(missing, false) || actors.count() != 0 || actors.row() != -1 || actors.select(0) || !actors.directory().empty()) {
    return 9;
  }

  std::error_code error;
  return fs::remove(file, error) ? 0 : 10;
}
