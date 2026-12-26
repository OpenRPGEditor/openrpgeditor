#include "Editor/Project/ProjectReferences.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EventCode.hpp"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace files = rpgm::files;
using Visitor = editor::ProjectReferences;
using Reference = Visitor::Reference;
using Json = nlohmann::ordered_json;

bool verify(std::string_view filename, const Json& data, bool mz, bool sideView, std::initializer_list<Reference> expected, std::source_location at = std::source_location::current()) {
  std::vector<Reference> actual;
  Visitor::visit(filename, data, mz, sideView, [&](const Reference& ref) {
    actual.push_back(ref);
  });
  if (actual.size() != expected.size()) {
    std::fprintf(stderr, "ProjectReferencesTest:%u expected %zu references, got %zu\n", at.line(), expected.size(), actual.size());
    return false;
  }

  auto next = expected.begin();
  for (const auto& ref : actual) {
    const Json::json_pointer pointer(ref.pointer);
    if (ref.pointer != next->pointer || ref.directory != next->directory || ref.name != next->name || ref.extension != next->extension || !data.contains(pointer) || data.at(pointer) != ref.name) {
      std::fprintf(stderr, "ProjectReferencesTest:%u unexpected %s -> %s/%s%s\n", at.line(), ref.pointer.c_str(), ref.directory.c_str(), ref.name.c_str(), ref.extension.c_str());
      return false;
    }

    ++next;
  }

  return true;
}

Json command(EventCode code, Json parameters) {
  return {{"code", static_cast<int>(code)}, {"parameters", std::move(parameters)}};
}

Json sound(std::string name) {
  return {{"name", std::move(name)}, {"volume", 90}};
}

bool records() {
  const Json actor = {{"name", "Ignore"}, {"note", "img/faces/Ignore.png"}, {"characterName", "$Walk"}, {"faceName", "sub/顔"}, {"battlerName", "Hero"}};
  const auto actors = Json::array({nullptr, actor});
  const auto sets = Json::array({nullptr, {{"tilesetNames", {"Field", "", nullptr, 17, "Town"}}}});
  return verify(files::ACTORS, actors, false, false,
                {{"/1/characterName", "img/characters", "$Walk", ".png"}, {"/1/faceName", "img/faces", "sub/顔", ".png"}, {"/1/battlerName", "img/sv_actors", "Hero", ".png"}}) &&
         verify(files::ENEMIES, actors, true, true, {{"/1/battlerName", "img/sv_enemies", "Hero", ".png"}}) &&
         verify(files::ENEMIES, actors, false, false, {{"/1/battlerName", "img/enemies", "Hero", ".png"}}) &&
         verify(files::TILESETS, sets, true, false, {{"/1/tilesetNames/0", "img/tilesets", "Field", ".png"}, {"/1/tilesetNames/4", "img/tilesets", "Town", ".png"}}) &&
         verify(files::ITEMS, actors, true, false, {}) && verify(files::MAP_INFOS, actors, true, false, {});
}

bool systemAssets() {
  const Json data = {{"title1Name", "Sky"},
                     {"title2Name", ""},
                     {"boat", {{"characterName", "Boat"}, {"bgm", sound("Sail")}}},
                     {"sounds", Json::array({sound("Click")})},
                     {"victoryMe", sound("Victory")},
                     {"advanced", {{"mainFontFilename", "A.woff"}, {"numberFontFilename", "B.ttf"}, {"fallbackFonts", "Ignore"}}}};
  return verify(files::SYSTEM, data, true, false,
                {{"/title1Name", "img/titles1", "Sky", ".png"},
                 {"/victoryMe/name", "audio/me", "Victory", ".ogg"},
                 {"/sounds/0/name", "audio/se", "Click", ".ogg"},
                 {"/boat/characterName", "img/characters", "Boat", ".png"},
                 {"/boat/bgm/name", "audio/bgm", "Sail", ".ogg"},
                 {"/advanced/mainFontFilename", "fonts", "A.woff", ""},
                 {"/advanced/numberFontFilename", "fonts", "B.ttf", ""}}) &&
         verify(files::SYSTEM, Json{{"advanced", data.at("advanced")}}, false, false, {});
}

bool animations() {
  const Json legacy = {{"frames", Json::array()}, {"animation1Name", "Fire"}, {"animation2Name", "Smoke"}, {"timings", Json::array({{{"se", sound("Flame")}}})}};
  const Json modern = {{"effectName", "Magic"}, {"soundTimings", Json::array({{{"se", sound("Wind")}}})}};
  return verify(files::ANIMATIONS, Json::array({nullptr, legacy, modern}), true, false,
                {{"/1/animation1Name", "img/animations", "Fire", ".png"},
                 {"/1/animation2Name", "img/animations", "Smoke", ".png"},
                 {"/1/timings/0/se/name", "audio/se", "Flame", ".ogg"},
                 {"/2/effectName", "effects", "Magic", ".efkefc"},
                 {"/2/soundTimings/0/se/name", "audio/se", "Wind", ".ogg"}}) &&
         verify(files::ANIMATIONS, Json::array({nullptr, modern}), false, false, {});
}

bool maps() {
  const auto walk = command(EventCode::Change_Image, {"Soldier", 0});
  const auto step = command(EventCode::Play_SE_del_Movement, {sound("Step")});
  const Json route = {{"list", Json::array({walk, step})}};
  const auto list = Json::array({command(EventCode::Set_Movement_Route, {0, route}), command(EventCode::Movement_Route_Step, {walk}), command(EventCode::Movement_Route_Step, {step}),
                                 command(EventCode::Show_Text, {"Portrait", 0, 0, 0, "Not an asset"}), command(EventCode::Show_Picture, {1, "Scene"}), command(EventCode::Play_Movie, {"Intro"})});
  const Json page = {{"image", {{"characterName", "NPC"}}}, {"moveRoute", route}, {"list", list}};
  const Json event = {{"pages", Json::array({page})}};
  const Json data = {{"parallaxName", "Dawn"}, {"bgm", sound("Theme")}, {"bgs", sound("Rain")}, {"events", Json::array({nullptr, event})}};
  return verify(files::mapName(1001), data, true, true,
                {{"/parallaxName", "img/parallaxes", "Dawn", ".png"},
                 {"/bgm/name", "audio/bgm", "Theme", ".ogg"},
                 {"/bgs/name", "audio/bgs", "Rain", ".ogg"},
                 {"/events/1/pages/0/image/characterName", "img/characters", "NPC", ".png"},
                 {"/events/1/pages/0/moveRoute/list/0/parameters/0", "img/characters", "Soldier", ".png"},
                 {"/events/1/pages/0/moveRoute/list/1/parameters/0/name", "audio/se", "Step", ".ogg"},
                 {"/events/1/pages/0/list/0/parameters/1/list/0/parameters/0", "img/characters", "Soldier", ".png"},
                 {"/events/1/pages/0/list/0/parameters/1/list/1/parameters/0/name", "audio/se", "Step", ".ogg"},
                 {"/events/1/pages/0/list/1/parameters/0/parameters/0", "img/characters", "Soldier", ".png"},
                 {"/events/1/pages/0/list/2/parameters/0/parameters/0/name", "audio/se", "Step", ".ogg"},
                 {"/events/1/pages/0/list/3/parameters/0", "img/faces", "Portrait", ".png"},
                 {"/events/1/pages/0/list/4/parameters/1", "img/pictures", "Scene", ".png"},
                 {"/events/1/pages/0/list/5/parameters/0", "movies", "Intro", ".webm"}}) &&
         verify("Map001.json.bak", data, true, true, {}) && verify(files::MAP_INFOS, data, true, true, {});
}

bool events() {
  const auto list = Json::array({command(EventCode::Change_Actor_Images, {1, "Walk", 0, "Face", 0, "Fight"}),
                                 command(EventCode::Change_Vehicle_BGM, {1, sound("Ride")}),
                                 command(EventCode::Play_SE, {sound("Ping")}),
                                 command(EventCode::Change_Battle_Back, {"Floor", "Wall"}),
                                 command(EventCode::Show_Text, {nullptr, "Ignore"}),
                                 command(EventCode::Play_Movie, Json::object()),
                                 command(EventCode::Change_Image, {"Not a route"}),
                                 nullptr,
                                 {{"code", "231"}, {"parameters", {1, "Ignore"}}}});
  const Json common = {{"list", list}};
  const Json troop = {{"pages", Json::array({Json{{"list", Json::array({command(EventCode::Change_Parallax, {"Clouds"})})}}})}};
  return verify(files::COMMON_EVENTS, Json::array({nullptr, common}), false, true,
                {{"/1/list/0/parameters/1", "img/characters", "Walk", ".png"},
                 {"/1/list/0/parameters/3", "img/faces", "Face", ".png"},
                 {"/1/list/0/parameters/5", "img/sv_actors", "Fight", ".png"},
                 {"/1/list/1/parameters/1/name", "audio/bgm", "Ride", ".ogg"},
                 {"/1/list/2/parameters/0/name", "audio/se", "Ping", ".ogg"},
                 {"/1/list/3/parameters/0", "img/battlebacks1", "Floor", ".png"},
                 {"/1/list/3/parameters/1", "img/battlebacks2", "Wall", ".png"}}) &&
         verify(files::TROOPS, Json::array({nullptr, troop}), true, false, {{"/1/pages/0/list/0/parameters/0", "img/parallaxes", "Clouds", ".png"}});
}
} // namespace

int main() {
  return records() && systemAssets() && animations() && maps() && events() ? EXIT_SUCCESS : EXIT_FAILURE;
}
