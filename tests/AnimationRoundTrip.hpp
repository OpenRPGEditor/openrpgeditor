#pragma once

#include "Database/Serializable/AnimationsSerializer.hpp"

#include <filesystem>
#include <fstream>

inline bool animationFileRoundTrip(const std::filesystem::path& source, const std::filesystem::path& scratch) {
  using Json = nlohmann::ordered_json;
  std::ifstream reference(source, std::ios::binary);
  if (!reference) {
    return false;
  }

  const auto expected = Json::parse(reference, nullptr, false);
  if (!expected.is_array()) {
    return false;
  }

  AnimationsSerializer reader(source.string());
  std::ifstream input(source, std::ios::binary);
  if (!input) {
    return false;
  }

  reader.deserialize(input);
  if (input.fail() || reader.data().isModified()) {
    return false;
  }

  const auto path = scratch / "animation-round-trip-output.json";
  {
    std::ofstream out(path, std::ios::binary);
    AnimationsSerializer writer(reader.data(), path.string());
    writer.serialize(out);
    if (!out) {
      return false;
    }
  }

  std::ifstream result(path, std::ios::binary);
  return result && Json::parse(result, nullptr, false) == expected;
}

inline bool animationRoundTrip(const std::filesystem::path& scratch) {
  using Json = nlohmann::ordered_json;
  const auto source = scratch / "animation-round-trip-input.json";
  const auto rows = Json::parse(R"([null,
    {"id":1,"name":"Cells","frames":[[],[[0,60.5,-25.5,100,0,0,255,1]]],"timings":[{"conditions":1,"flashColor":[255,128,40,240],"frame":0,"se":null}],"extra":{"note":1}},
    null,{"id":3,"name":"Spark","displayType":1,"effectName":"Spark","rotation":{"x":0,"y":90,"z":0,"other":1},"offsetX":12,"offsetY":-7,"speed":110,"scale":50,
      "flashTimings":[{"frame":4,"duration":30,"color":[255,0,0,255],"extra":2}],
      "soundTimings":[{"frame":4,"se":{"name":"Fire","volume":80,"pitch":100,"pan":20,"plugin":true}},{"frame":4,"custom":42}]}
    ])",
                                nullptr, false);
  if (rows.is_discarded()) {
    return false;
  }

  std::ofstream(source) << rows;
  if (!animationFileRoundTrip(source, scratch)) {
    return false;
  }

  Animation cells;
  if (!cells.read(rows[1]) || cells.effect() || cells.frames()[1][0].x() != 60.5 || cells.timing(0).se() || !cells.timing(0).getToolTip(false).empty()) {
    return false;
  }

  cells.frames()[1][0].setY(1.5);
  auto changed = rows[1];
  changed["frames"][1][0][2] = 1.5;
  if (!cells.isModified() || Json(cells) != changed) {
    return false;
  }

  cells.restoreOriginal();
  if (Json(cells) != rows[1]) {
    return false;
  }

  Animation effect;
  if (!effect.read(rows[3]) || !effect.effect() || effect.effect()->soundTimings.size() != 2 || effect.effect()->rotation.y != 90) {
    return false;
  }

  auto edit = *effect.effect();
  edit.speed = 75;
  edit.flashTimings.front().frame = 8;
  effect.setEffect(std::move(edit));
  changed = rows[3];
  changed["speed"] = 75;
  changed["flashTimings"][0]["frame"] = 8;
  if (!effect.isModified() || Json(effect) != changed) {
    return false;
  }

  effect.restoreOriginal();
  if (effect.isModified() || Json(effect) != rows[3]) {
    return false;
  }

  AnimationsSerializer reader(source.string());
  {
    std::ifstream input(source);
    reader.deserialize(input);
    if (input.fail()) {
      return false;
    }
  }

  for (const auto* bad : {R"({"frames":[[[1,2]]]})", R"({"frames":[["bad"]]})", R"({"frames":[],"timings":[{"flashColor":[1]}]})", R"({"soundTimings":[{"se":{"pan":false}}]})",
                          R"({"flashTimings":[{"color":false}]})", R"({"rotation":{"z":[]}})", R"({"id":4294967296})", R"({"effectName":42})"}) {
    std::ofstream(source) << "[null,{\"id\":9}," << bad << "]";
    std::ifstream input(source);
    reader.deserialize(input);
    if (!input.fail() || reader.data().animations().size() != 4 || Json(reader.data().animations()[3]) != rows[3]) {
      return false;
    }
  }

  return true;
}
