#pragma once

#include "Database/Serializable/SystemSerializer.hpp"

#include <filesystem>
#include <fstream>

inline bool checkSystemRoundTrip(const std::filesystem::path& root) {
  using Json = nlohmann::ordered_json;
  const auto original = Json::parse(R"({
    "gameTitle":"Original",
    "advanced":{"screenWidth":816,"extra":{"value":null}},
    "battleSystem":2,"optAutosave":true,"optKeyItemsNumber":false,
    "itemCategories":[true,true,false,true],
    "titleCommandWindow":{"background":1,"offsetX":30},
    "terms":{"messages":{"touchUI":"Touch","plugin":{"key":1}}},
    "sounds":[{"name":"Bell","volume":80,"plugin":[2,null]}, {"name":"Cancel"}],
    "windowTone":[1,2,3,90],
    "hasEncryptedImages":true,"encryptionKey":"example",
    "pluginData":{"values":[1,null,false]}
  })",
                                    nullptr, false);
  if (original.is_discarded()) {
    return false;
  }

  const auto path = root / "SystemRoundTrip.json";
  if (!(std::ofstream(path) << original.dump())) {
    return false;
  }

  SystemSerializer input(path.string());
  std::ifstream stream(path);
  input.deserialize(stream);
  if (stream.fail() || Json(input.data()) != original) {
    return false;
  }

  stream.close();

  auto system = input.data();
  if (system.sounds().size() != 2 || !system.hasEncryptedImages()) {
    return false;
  }

  system.setGameTitle("Edited");
  system.setWindowTone({4, 5, 6});
  system.sounds().front().setVolume(50);
  system.sounds().pop_back();
  auto edited = original;
  edited["gameTitle"] = "Edited";
  edited["windowTone"] = {4, 5, 6, 90};
  edited["sounds"][0]["volume"] = 50;
  edited["sounds"].erase(1);
  if (Json(system) != edited || Json(input.data()) != original) {
    return false;
  }

  SystemSerializer output(system, path.string());
  std::ofstream saved(path);
  output.serialize(saved);
  saved.close();
  if (saved.fail()) {
    return false;
  }

  std::ifstream result(path);
  return Json::parse(result, nullptr, false) == edited;
}
