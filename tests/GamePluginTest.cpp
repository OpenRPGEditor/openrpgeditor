#include "Database/Plugins.hpp"
#include "Editor/Map/EventGraphic.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/PluginPreview.hpp"
#include <string_view>
#include <system_error>

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {
namespace fs = std::filesystem;

bool verify(const fs::path& project) {
  const auto directory = project / "js";
  std::error_code error;
  fs::create_directories(directory / "plugins", error);
  if (error) {
    return false;
  }

  const auto config = directory / "plugins.js";
  const auto script = directory / "plugins/PixelShift.js";
  const auto read = [&] {
    return Plugins::load(config);
  };
  std::ofstream(config) << R"(// Project created in MV
var $plugins =
[{"name":"PixelShift","status":true,"parameters":{},"extra":"preserve"}];
)";
  std::ofstream(script) << "Game_CharacterBase.prototype.shiftY = function() { return this.isObjectCharacter() ? 0 : 0; };";
  auto plugins = read();
  if (!plugins.valid() || editor::previewCharacterShift(plugins, project) != 0 || plugins.plugins.size() != 1) {
    return false;
  }

  editor::EventGraphic actor;
  editor::MapTiles tiles;
  if (actor.shiftY(tiles) != 6) {
    return false;
  }

  tiles.characterShift = editor::previewCharacterShift(plugins, project).value_or(6);
  if (actor.shiftY(tiles) != 0) {
    return false;
  }

  std::ofstream(script) << "Game_CharacterBase.prototype.shiftY=function(){return this.isObjectCharacter()?0:3;};";
  if (editor::previewCharacterShift(read(), project) != 3) {
    return false;
  }

  tiles.characterShift = 3;
  actor.objectCharacter = true;
  if (actor.shiftY(tiles) != 0) {
    return false;
  }

  actor.objectCharacter = false;
  actor.tileId = 1;
  if (actor.shiftY(tiles) != 0) {
    return false;
  }

  plugins.plugins.front().status = false;
  if (!plugins.serialize(config)) {
    return false;
  }

  plugins = read();
  if (!plugins.valid() || editor::previewCharacterShift(plugins, project) || plugins.plugins.size() != 1 || plugins.plugins.front().extra.value("extra", "") != "preserve") {
    return false;
  }

  std::ofstream(config) << R"(var $plugins = [{"name":"PixelShift","status":true,"parameters":{}}];)";
  std::ofstream(script) << "Game_CharacterBase.prototype.shiftY=function(){return customOffset();};";
  if (editor::previewCharacterShift(read(), project)) {
    return false;
  }

  std::ofstream(script) << "// Game_CharacterBase.prototype.shiftY=function(){return 0;};";
  if (editor::previewCharacterShift(read(), project)) {
    return false;
  }

  for (const auto* statement : {"return0;", "return\n0;", "return 0; run();"}) {
    std::ofstream(script) << "Game_CharacterBase.prototype.shiftY=function(){" << statement << "};";
    if (editor::previewCharacterShift(read(), project).has_value()) {
      return false;
    }
  }

  for (const auto* invalid : {"var $plugins = [{", "var $plugins = [null];", "var $plugins = [{\"name\":5}];", "var $plugins = []; extra();"}) {
    std::ofstream(config) << invalid;
    const auto broken = read();
    if (broken.valid() || broken.serialize(config) || fs::file_size(config, error) != std::string_view(invalid).size() || error) {
      return false;
    }
  }

  return true;
}
} // namespace

int main(int argc, char* const* argv) {
  if (argc != 2 || !verify(argv[1])) {
    static_cast<void>(std::fputs("Project plugin preview or safe round trip failed\n", stderr));
    return 1;
  }

  return 0;
}
