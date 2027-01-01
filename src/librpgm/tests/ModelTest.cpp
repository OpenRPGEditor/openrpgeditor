#include "Database/AttackMotions.hpp"
#include "Database/Audio.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommandPreset.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommandSequence.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/Map.hpp"
#include "Database/SystemFields.hpp"
#include "Database/SystemImages.hpp"
#include "Database/SystemPositions.hpp"
#include "Database/Template.hpp"
#include "Database/TemplateColor.hpp"
#include "Database/TemplateRecords.hpp"
#include "Database/Templates.hpp"
#include "Database/WindowTone.hpp"
#include "Utils/SignalSlot.hpp"
#include "Utils/Translation.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {
struct VolumeListener {
  Audio* source{};
  int volume{};
  int calls{};

  void changed(Audio* audio, int value) {
    source = audio;
    volume = value;
    ++calls;
  }
};

bool checkAttackMotions() {
  using Json = nlohmann::ordered_json;
  using Field = rpgm::AttackMotions::Field;
  const auto system = Json::parse(R"({"weaponTypes":["","Sword","Bow"],"attackMotions":[{"type":0,"extra":7},{"weaponImageId":88}]})", nullptr, false);
  const rpgm::AttackMotions motions(system);
  const int thrust = magic_enum::enum_integer(MotionType::Thrust);
  const int swing = magic_enum::enum_integer(MotionType::Swing);
  if (motions.size() != 3 || motions.weapon(2) != "Bow" || motions.value(3, Field::Type) || motions.value(2, Field::Type) != thrust || motions.change(2, Field::Type, thrust)) {
    return false;
  }

  if (motions.value(1, Field::Image) != 88 || motions.change(1, Field::Image, 89) || motions.change(1, Field::Type, thrust)) {
    return false;
  }

  const auto existing = motions.change(0, Field::Type, swing);
  if (!existing || existing->path != "/attackMotions/0/type" || existing->value != swing) {
    return false;
  }

  const auto extended = motions.change(2, Field::Type, swing);
  if (!extended || extended->path != "/attackMotions" || extended->value.size() != 3 || extended->value.at(2).at("type") != swing) {
    return false;
  }

  const auto& original = system.at("attackMotions");
  return extended->value.at(0) == original.at(0) && extended->value.at(1) == original.at(1);
}

bool checkSystemTypes() {
  using Json = nlohmann::ordered_json;
  const auto system = Json::parse(R"({"partyMembers":[1,2],"elements":[null,"Fire","",null],"armorTypes":false,"equipTypes":["","Weapon"],"skillTypes":["",42]})", nullptr, false);
  for (const auto* key : {"partyMembers", "armorTypes", "other"}) {
    const rpgm::SystemTypeList invalid(system, key);
    if (invalid.available() || invalid.resized(0) || invalid.name(1) != nullptr) {
      return false;
    }
  }

  const rpgm::SystemTypeList weapons(system, "weaponTypes");
  if (!weapons.available() || weapons.maximum() != 0 || weapons.resized(2) != Json::array({"", "", ""}) || system.contains("weaponTypes")) {
    return false;
  }

  const rpgm::SystemTypeList elements(system, "elements");
  if (elements.name(0) != nullptr || elements.name(3) != nullptr || elements.name(4) != nullptr || elements.removesData(1) || !elements.removesData(0)) {
    return false;
  }

  const rpgm::SystemTypeList skills(system, "skillTypes");
  const rpgm::SystemTypeList equipment(system, "equipTypes");
  return skills.name(1) == nullptr && skills.removesData(0) && !equipment.resized(0) && !elements.resized(-1) && elements.resized(1) == Json::array({nullptr, "Fire"}) &&
         elements.resized(4) == Json::array({nullptr, "Fire", "", nullptr, ""}) && elements.maximum() == 3;
}

bool checkDefaultTerms(bool mz) {
  const auto terms = rpgm::defaultTerms(mz);
  const auto& basic = terms.at("basic");
  const auto& params = terms.at("params");
  const auto& commands = terms.at("commands");
  const auto& messages = terms.at("messages");
  return basic.size() == 10 && basic.front() == "Level" && params.size() == 10 && params.front() == "Max HP" && commands.size() == 26 && commands.at(20).is_null() && commands.at(23).is_null() &&
         commands.back() == "Sell" && messages.contains("victory") && messages.contains("touchUI") == mz && messages.contains("autosave") == mz;
}

bool checkSystemOptions() {
  using Json = nlohmann::ordered_json;
  const auto blank = Json::object();
  const auto menu = rpgm::systemOption(blank, "/menuCommands/1", false);
  const auto category = rpgm::systemOption(blank, "/itemCategories/3", true);
  if (!menu || !menu->enabled || menu->path != "/menuCommands" || menu->toggled != Json::array({true, false, true, true, true, true}) || !category || !category->enabled ||
      category->path != "/itemCategories" || category->toggled != Json::array({true, true, true, false}) || !blank.empty()) {
    return false;
  }

  const auto malformed = Json::parse(R"({"optDisplayTp":1,"menuCommands":{"0":true},"itemCategories":[true,null,false,true,true],"custom":true})", nullptr, false);
  for (const auto* path : {"/optDisplayTp", "/custom", "/menuCommands/0", "/itemCategories/1", "/itemCategories/4", "/itemCategories/01"}) {
    if (rpgm::systemOption(malformed, path, true)) {
      return false;
    }
  }

  const auto existing = rpgm::systemOption(malformed, "/itemCategories/2", true);
  const auto followers = rpgm::systemOption(blank, "/optFollowers", false);
  return existing && !existing->enabled && existing->path == "/itemCategories/2" && existing->toggled == true && followers && !followers->enabled &&
         !rpgm::systemOption(blank, "/itemCategories/0", false) && !rpgm::systemOption(blank, "/optAutosave", false);
}

bool checkSystemFields() {
  using Json = nlohmann::ordered_json;
  const auto blank = Json::object();
  if (rpgm::systemText(blank, "/gameTitle") != "" || rpgm::systemText(blank, "/currencyUnit") != "" || rpgm::systemText(blank, "/terms/basic/0") || !blank.empty()) {
    return false;
  }

  const auto system = Json::parse(R"({"gameTitle":null,"currencyUnit":5,"terms":{"basic":["HP",null]},"menuCommands":[false,1]})", nullptr, false);
  if (rpgm::systemText(system, "/gameTitle") || rpgm::systemText(system, "/currencyUnit") || rpgm::systemText(system, "/terms/basic/1")) {
    return false;
  }

  return rpgm::systemText(system, "/terms/basic/0") == "HP" && rpgm::systemFlag(system, "/menuCommands/0") == false && !rpgm::systemFlag(system, "/menuCommands/1");
}

bool checkWindowTone() {
  using Json = nlohmann::ordered_json;
  const auto& neutral = rpgm::neutralWindowTone();
  if (rpgm::readWindowTone(neutral) != rpgm::WindowTone{} || rpgm::withWindowTone(neutral, {256, 0, 0})) {
    return false;
  }

  const auto edited = rpgm::withWindowTone(neutral, {-10, 20, 30});
  return edited && *edited == Json::array({-10, 20, 30, 0}) && neutral == Json::array({0, 0, 0, 0});
}

bool checkSystemImages() {
  using Json = nlohmann::ordered_json;
  auto system = Json::parse(R"({"extra":true,"title2Name":"Clouds","battleback1Name":null})", nullptr, false);
  const auto original = system;
  const rpgm::SystemImages title(true);
  const rpgm::SystemImages battle(false);
  const auto names = title.read(system);
  if (!names || !names->first.empty() || names->second != "Clouds" || !title.write(system, *names) || system != original) {
    return false;
  }

  if (battle.read(system) || battle.write(system, {}) || system != original || title.read(Json::array())) {
    return false;
  }

  if (!title.write(system, {.first = "Castle", .second = {}})) {
    return false;
  }

  return system == Json::parse(R"({"extra":true,"title2Name":"","battleback1Name":null,"title1Name":"Castle"})", nullptr, false);
}

bool checkSystemPositions() {
  using Json = nlohmann::ordered_json;
  const auto system = Json::parse(R"({"startMapId":1,"boat":{"startMapId":4,"extra":true},"ship":null,"airship":{"characterIndex":-1,"startX":"bad"}})", nullptr, false);
  const rpgm::SystemPositions positions(system);
  if (!positions.usesMap(1) || !positions.usesMap(4) || positions.usesMap(0) || positions.usesMap(2)) {
    return false;
  }

  if (positions.start(2) || positions.start(3) || positions.image(1) || positions.image(2) || positions.start(4) || positions.image(3)) {
    return false;
  }

  const auto start = positions.start(1);
  const auto moved = positions.move(1, {.mapId = 0, .x = 3, .y = 2});
  if (!start || start->x != 0 || !moved || moved->path != "/boat" || moved->value.at("startX") != 0 || moved->value.at("extra") != true) {
    return false;
  }

  const auto image = positions.setImage(0, {.name = "Vehicle", .index = 1});
  return image && image->path == "/boat" && image->value.at("extra") == true && image->value.at("startMapId") == 4 && !system.at("boat").contains("characterName");
}

bool checkEncounter() {
  using Json = nlohmann::ordered_json;
  Map::Encounter encounter;
  encounter.setRegion(1, 7);
  encounter.restoreOriginal();
  if (!encounter.regionSet().empty() || encounter.isModified()) {
    return false;
  }

  encounter.setRegion(0, 0);
  if (!encounter.hasPendingChanges() || encounter.regionSet() != std::vector{0}) {
    return false;
  }

  encounter.markSaved();
  encounter.setRegion(-1, 3);
  encounter.setRegion(0, 0);
  if (encounter.isModified()) {
    return false;
  }

  encounter.setRegion(2, 4);
  encounter.setRegion(0, 1);
  encounter.restoreOriginal();
  if (encounter.regionSet() != std::vector{0}) {
    return false;
  }

  const auto large = std::numeric_limits<Json::number_unsigned_t>::max();
  from_json({{"troopId", large}, {"weight", large}, {"regionSet", {0, large, 7}}}, encounter);
  if (encounter.troopId() != 0 || encounter.weight() != 0 || encounter.regionSet() != std::vector{0, 0, 7}) {
    return false;
  }

  encounter.setWeight(9);
  from_json({{"troopId", 2}}, encounter);
  encounter.restoreOriginal();
  return !encounter.isModified() && encounter.troopId() == 2 && encounter.weight() == 0 && encounter.regionSet().empty();
}

bool checkTemplateRecords() {
  using Json = nlohmann::ordered_json;
  using Type = Template::TemplateType;
  using Color = rpgm::TemplateColor;
  const Json channels = Json::array({12, 42, 700, -17, 733});
  const Json tint = {{"type", Type::Tint}, {"parameters", channels}, {"plugin", true}, {"commands", "[]"}};
  const auto typed = rpgm::TemplateRecords::read(tint);
  if (!typed || typed->type() != Type::Tint || typed->parameters().at(2) != 700 || rpgm::TemplateRecords::read(Json{{"name", false}})) {
    return false;
  }

  const auto flash = rpgm::TemplateRecords::converted(tint, Type::Flash);
  if (flash.at("parameters") != Json::array({12, 42, 255, 0, 733}) || !flash.at("plugin").get<bool>() || flash.at("commands") != "[]" || tint.at("parameters") != channels) {
    return false;
  }

  if (Color::edited(Type::Tint, channels, 1, -32) != Json::array({12, -32, 700, -17, 733}) || Color::edited(Type::Flash, nullptr, 2, -32) != Json::array({0, 0, 0, 0}) ||
      !Color::edited(Type::Command, channels, 0, 1).is_null() || !Color::edited(Type::Tint, channels, Color::CHANNELS, 1).is_null()) {
    return false;
  }

  const Json event{{"type", Type::Event}};
  return rpgm::TemplateRecords::converted(event, Type::Tint).is_null() && rpgm::TemplateRecords::converted(tint, Type::Event).is_null();
}

bool checkCommandPresets() {
  using Json = nlohmann::ordered_json;
  using Type = Template::TemplateType;
  const Json sparse = {{"name", "Greeting"}, {"commands", "[]"}};
  const Json event = {{"type", Type::Event}, {"name", "Door"}, {"commands", "{}"}};
  const Json command = {{"type", Type::Command}, {"name", "Second"}, {"commands", "draft"}};
  Json document = {{"templates", Json::array({sparse, event, command})}};
  auto templates = document.get<Templates>();
  const auto typed = rpgm::commandPresets(templates);
  if (templates.templateList(Type::Command).size() != 2 || templates.templateList(Type::Event).size() != 1) {
    return false;
  }

  auto& entries = document.at("templates");
  entries.push_back(Json{{"name", "Invalid"}, {"type", false}, {"commands", "[]"}});
  entries.push_back(Json{{"name", "Invalid"}, {"commands", Json::array()}});
  const auto published = rpgm::commandPresets(document);
  entries.clear();
  document.get_to(templates);
  if (!templates.templateList(Type::Command).empty() || !templates.templateList(Type::Event).empty()) {
    return false;
  }

  if (!rpgm::commandPresets(document).empty() || published.size() != 2 || typed.size() != published.size()) {
    return false;
  }

  for (std::size_t index = 0; index < published.size(); ++index) {
    if (published.at(index).name != typed.at(index).name || published.at(index).commands != typed.at(index).commands) {
      return false;
    }
  }

  return published.front().name == "Greeting" && published.back().commands == "draft";
}

bool checkSignals() {
  VolumeListener listener;
  Audio audio;
  auto& changed = audio.volumeModified();
  changed.connect<&VolumeListener::changed>(&listener);
  changed.connect<&VolumeListener::changed>(&listener);
  audio.setVolume(48);
  if (listener.source != &audio || listener.volume != 48 || listener.calls != 1) {
    return false;
  }

  changed.disconnect<&VolumeListener::changed>(&listener);
  emit_signal(changed, &audio, 60);
  changed.connect<&VolumeListener::changed>(&listener);
  changed.disconnect(&listener);
  audio.setVolume(75);
  return listener.calls == 1 && changed.is_empty();
}
} // namespace

int main() {
  if (!checkTemplateRecords() || !checkCommandPresets()) {
    return EXIT_FAILURE;
  }

  if (!checkSignals() || !checkEncounter() || !checkAttackMotions() || !checkSystemTypes() || !checkDefaultTerms(false) || !checkDefaultTerms(true) || !checkSystemOptions() || !checkSystemFields() ||
      !checkWindowTone() || !checkSystemImages() || !checkSystemPositions()) {
    return EXIT_FAILURE;
  }

  using Json = nlohmann::ordered_json;
  auto list = Json::parse(R"([
    {"code":101,"indent":0,"parameters":["",0,0,2]},
    {"code":401,"indent":0,"parameters":["standalone"]},
    {"code":0,"indent":0,"parameters":[]}
  ])",
                          nullptr, false);

  using Pairs = rpgm::CommandPairs;
  for (const auto& pair : Pairs::REGISTRATIONS) {
    const auto child = magic_enum::enum_integer(pair.child);
    const auto parent = magic_enum::enum_integer(pair.parent);
    const auto entry = Pairs::lookup(pair.child);
    if (!entry || entry->parent != pair.parent || entry->role != pair.role) {
      return EXIT_FAILURE;
    }

    if (pair.role == Pairs::Role::Continuation) {
      if (CommandRows::parentCode(child) != parent || Pairs::continuation(pair.parent) != pair.child) {
        return EXIT_FAILURE;
      }
    } else if (CommandRows::parentCode(child) >= 0 || !Pairs::separateEnd(pair.parent)) {
      return EXIT_FAILURE;
    }
  }

  if (Pairs::lookup(EventCode::Event_Dummy) || CommandRows::parentCode(9999) != -1) {
    return EXIT_FAILURE;
  }

  CommandParser parser;
  const auto first = parser.parse(list);
  const auto second = parser.parse(list);
  if (first.size() != 2 || second.size() != first.size()) {
    return EXIT_FAILURE;
  }

  CommandRows rows;
  rows.parse(list);
  const auto* parent = rows.command(0);
  if (parent == nullptr || parent->code() != EventCode::Show_Text || rows.command(1) != parent) {
    return EXIT_FAILURE;
  }

  rpgm::CommandSequence commands(list);
  if (commands.messageText(0) != "standalone" || !commands.erase(1) || list.size() != 1 || !commands.insertionPoint(0)) {
    return EXIT_FAILURE;
  }

  rpgm::i18n::setTranslator([](std::string_view source) {
    return std::string(source) + "!";
  });
  const auto translated = rpgm::i18n::translate("Text");
  rpgm::i18n::setTranslator(nullptr);
  if (translated != "Text!" || rpgm::i18n::translate("Text") != "Text") {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
