#include "Database/TilesetDocument.hpp"

#include <cstdlib>
#include <limits>
#include <nlohmann/json.hpp>
#include <print>
#include <source_location>
#include <string>

namespace {
using Json = nlohmann::ordered_json;
using ProjectFiles::TilesetDocument;

bool require(bool ok, std::source_location source = std::source_location::current()) {
  if (!ok) {
    std::println(stderr, "TilesetDocumentTest failed at line {}", source.line());
  }

  return ok;
}

bool verifyResize(const Json& data) {
  TilesetDocument model;
  if (!require(model.load(data) && model.canResize() && model.maximum() == 5 && model.records().size() == 2) || !require(model.setMaximum(1, 1) == -1 && !model.canUndo()) ||
      !require(model.setMaximum(std::numeric_limits<int>::max(), 1) == -1 && !model.isModified()) || !require(model.setMaximum(3, 1) == 0 && model.isModified() && model.records().size() == 1)) {
    return false;
  }

  auto saved = data;
  model.overlay(saved);
  if (!require(saved.size() == 4 && saved.at(3).is_null() && saved.at(2) == data.at(2))) {
    return false;
  }

  model.checkpoint();
  if (!require(!model.isModified() && model.savedMaximum() == 3 && model.undo(0).row == 1 && model.isModified())) {
    return false;
  }

  model.overlay(saved);
  if (!require(saved.dump() == data.dump()) || !require(model.undo(1, true).row == 0 && !model.isModified()) ||
      !require(model.setMaximum(10001, 0) == 0 && model.maximum() == 10001 && model.records().back().index == 10001 && model.records().back().flags.empty())) {
    return false;
  }

  model.overlay(saved);
  if (!require(saved.size() == 10002 && saved.at(10001).at("tilesetNames").size() == 9 && saved.at(5).at("name").get_ref<const std::string&>().empty() && !saved.at(5).contains("extra"))) {
    return false;
  }

  model.discard();
  return require(!model.canUndo() && !model.canRedo() && !model.isModified() && model.maximum() == 3);
}

bool verifyHistory(const Json& data) {
  TilesetDocument model;
  if (!require(model.load(data))) {
    return false;
  }

  model.setSheet(1, 8, "Dungeon");
  model.setFlags(1, 2048, 48, 65535);
  if (!require(model.flag(1, 2095) == 65535 && model.flag(1, 2096) == 0) || !require(model.setMaximum(2, 1) == 0 && model.undo(0).row == 1 && model.flag(1, 2048) == 65535)) {
    return false;
  }

  model.undo(1);
  const auto selection = model.undo(0);
  if (!require(selection.row == 1 && selection.sheet == 8 && !model.isModified() && model.canRedo())) {
    return false;
  }

  model.setName(1, "New");
  model.setKind(1, 0);
  model.setNote(1, "Text");
  auto saved = data;
  model.overlay(saved);
  return require(!model.canRedo() && saved.at(5).at("name") == "New" && saved.at(5).at("mode") == 0 && saved.at(5).at("note") == "Text" && saved.at(5).at("extra") == data.at(5).at("extra"));
}

bool verifyFieldHistory(const Json& data) {
  TilesetDocument model;
  if (!require(model.load(data))) {
    return false;
  }

  model.setFlags(0, 1, 1, 15);
  model.setName(1, "Forest");
  model.setKind(1, 0);
  model.setSheet(1, 2, "Outside");
  model.setFlags(1, 2048, 48, 0);

  const auto sheet = model.undo(0);
  if (!require(sheet.row == 1 && sheet.sheet == 2 && model.records().at(1).sheets.at(2).empty())) {
    return false;
  }

  if (!require(model.undo(0).row == 1 && model.records().at(1).kind == 1 && model.records().at(1).name == "Forest")) {
    return false;
  }

  if (!require(model.undo(0).row == 1 && model.records().at(1).name == "Cave" && model.flag(0, 1) == 15)) {
    return false;
  }

  model.undo(1);
  if (!require(!model.canUndo() && !model.isModified() && model.flag(0, 1) == 2)) {
    return false;
  }

  model.setName(1, "Cave");
  model.setKind(1, 1);
  model.setFlags(0, 1, 1, 2);
  model.setFlags(1, 2048, 48, 0);
  if (!require(!model.canUndo() && model.canRedo())) {
    return false;
  }

  model.undo(1, true);
  model.undo(0, true);
  model.checkpoint();
  model.undo(0, true);
  if (!require(model.isModified() && model.records().at(1).kind == 0 && model.records().at(1).name == "Forest" && model.flag(0, 1) == 15)) {
    return false;
  }

  model.undo(1);
  model.setName(1, "Forest");
  return require(!model.isModified() && model.canRedo());
}

bool verifyLoad(const Json& data) {
  TilesetDocument model;
  auto malformed = data;
  malformed.at(5).at("id") = 8;
  if (!require(model.load(malformed) && !model.canResize() && model.setMaximum(3, 1) == -1)) {
    return false;
  }

  model.setName(0, "Untouched");
  malformed.at(2).at("flags").push_back(-1);
  return require(!model.load(malformed) && model.isModified() && model.records().front().name == "Untouched");
}
} // namespace

int main() {
  const auto data = Json::parse(R"([null,null,{"id":2,"name":"Field","flags":[0,2],"tilesetNames":["","","","","","","","",""]},null,null,
    {"id":5,"extra":{"value":2},"name":"Cave","tilesetNames":["","","","","","","","",""],"flags":[1]}])",
                                nullptr, false);
  return verifyResize(data) && verifyHistory(data) && verifyFieldHistory(data) && verifyLoad(data) ? EXIT_SUCCESS : EXIT_FAILURE;
}
