#include "Editor/Scripting/Import/Converter.hpp"
#include <fstream>
#include <iostream>
#include <lcf/lmu/reader.h>

int main(int argc, char** argv) {
  if (argc != 2) {
    return 1;
  }

  const auto file = std::filesystem::path("fixture.lmu");
  lcf::rpg::Map map;
  auto& event = map.events.emplace_back();
  event.ID = 1;
  auto& page = event.pages.emplace_back();
  page.ID = 1;
  auto& wait = page.event_commands.emplace_back();
  wait.code = int(lcf::rpg::EventCommand::Code::Wait);
  wait.parameters = {5};
  auto& message = page.event_commands.emplace_back();
  message.code = int(lcf::rpg::EventCommand::Code::ShowMessage);
  message.string = "A \"test\"";
  page.move_route.move_commands.emplace_back().command_id = 1;
  if (!lcf::LMU_Reader::Save(file.string(), map, lcf::EngineVersion::e2k3)) {
    return 2;
  }

  std::ifstream script(argv[1]);
  std::string source(std::istreambuf_iterator<char>(script), {});
  auto result = ore::script::convert(file, source);
  if (!result) {
    std::cerr << result.error;
    return 3;
  }

  const auto& first = result.data["events"][0]["pages"][0];
  if (first["list"].size() < 3 || first["list"][0]["parameters"][0] != 30 || first["list"][1]["code"] != 101 || first["list"][2]["parameters"][0] != "A \"test\"" ||
      first["moveRoute"]["list"][0]["code"] != 3) {
    return 4;
  }

  auto custom = ore::script::convert(file, R"(
    void convert_EventCommand_Wait() { lcf::emit("42"); }
    void convert_EventCommand() { lcf::emit("23"); }
    void convert_MoveCommand_move_right() { lcf::emit("77"); }
    void convert_EventPage() { lcf::emit("[" + lcf::json("event_commands") + "," + lcf::json("move_route") + "]"); }
  )");
  if (!custom) {
    return 5;
  }

  auto& converted = custom.data["events"][0]["pages"][0];
  if (converted[0][0] != 42 || converted[0][1] != 23 || converted[1]["move_commands"][0] != 77) {
    return 6;
  }

  if (ore::script::convert(file, "void convert_Event() { lcf::emit('bad'); }") || ore::script::convert(file, "invalid")) {
    return 7;
  }

  for (auto ext : {".rxdata", ".rvdata", ".rvdata2"}) {
    const auto path = std::string("fixture") + ext;
    const std::string name = "RPG::EventCommand";
    std::ofstream output(path, std::ios::binary);
    output << "\x04\x08o:" << char(name.size() + 5) << name << "\x06:\x0a@codei\x01\xe6";
    output.close();
    const auto rgss = ore::script::convert(path, "void convert_EventCommand_230() { rgss::emit(rgss::quote(rgss::engine())); }");
    if (!rgss || rgss.data != (path.ends_with(".rxdata") ? "XP" : path.ends_with(".rvdata") ? "VX" : "Ace")) {
      return 8;
    }
  }

  return 0;
}
