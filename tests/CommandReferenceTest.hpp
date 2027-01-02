#pragma once

#include "Database/Actor.hpp"
#include "Database/Actors.hpp"
#include "Database/Database.hpp"
#include "Database/Enums.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/ChangeEquipment.hpp"
#include "Database/Globals.hpp"
#include "Database/PictureEasing.hpp"
#include "Database/System.hpp"
#include "Database/Vehicle.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <string>
#include <vector>

inline bool testCommandFieldRecords(bool mz) {
  using Json = nlohmann::ordered_json;
  using Kind = editor::CommandReference::Kind;
  const auto check = [mz](EventCode code, const Json& args, size_t index, std::optional<Kind> expected) {
    Json row{{"code", magic_enum::enum_integer(code)}, {"parameters", args}};
    editor::EventFieldController controller(row);
    controller.load(magic_enum::enum_integer(code), mz);
    const auto& fields = controller.fields();
    const auto field = std::ranges::find(fields, index, &editor::EventFieldController::Field::index);
    if (field == fields.end() || field->record != expected || row.at("parameters") != args) {
      return false;
    }

    if (expected) {
      controller.setNumber(*field, 7);
      auto edited = args;
      edited.at(index) = 7;
      return row.at("parameters") == edited;
    }

    return true;
  };

  const auto gameData = [&](GameDataType type, std::optional<Kind> kind) {
    return check(
        EventCode::Control_Variables,
        Json::array({1, 1, magic_enum::enum_integer(VariableControlOperation::Set), magic_enum::enum_integer(VariableControlOperand::Game_Data), magic_enum::enum_integer(type), 1, 0, "extra"}), 5,
        kind);
  };

  if (!gameData(GameDataType::Item, Kind::Item) || !gameData(GameDataType::Weapon, Kind::Weapon) || !gameData(GameDataType::Armor, Kind::Armor) || !gameData(GameDataType::Actor, Kind::Actor) ||
      !gameData(GameDataType::Party, std::nullopt) || !gameData(GameDataType::Enemy, std::nullopt)) {
    return false;
  }

  const auto actor = [&](ActorConditionType test, Kind kind) {
    return check(EventCode::Conditional_Branch, Json::array({magic_enum::enum_integer(ConditionType::Actor), 1, magic_enum::enum_integer(test), 2, "extra"}), 3, kind);
  };

  const auto owned = [&](ConditionType type, Kind kind) {
    return check(EventCode::Conditional_Branch, Json::array({magic_enum::enum_integer(type), 1, true, "extra"}), 1, kind);
  };

  return actor(ActorConditionType::Class, Kind::Class) && actor(ActorConditionType::Skill, Kind::Skill) && actor(ActorConditionType::State, Kind::State) &&
         actor(ActorConditionType::Weapon, Kind::Weapon) && actor(ActorConditionType::Armor, Kind::Armor) && owned(ConditionType::Item, Kind::Item) && owned(ConditionType::Weapon, Kind::Weapon) &&
         owned(ConditionType::Armor, Kind::Armor) &&
         check(EventCode::Conditional_Branch, Json::array({magic_enum::enum_integer(ConditionType::Enemy), 0, magic_enum::enum_integer(EnemyConditionType::State), 2}), 3, Kind::State) &&
         check(EventCode::Conditional_Branch, Json::array({magic_enum::enum_integer(ConditionType::Actor), 1, magic_enum::enum_integer(ActorConditionType::Name), "Harold"}), 3, std::nullopt);
}

inline bool testCommandReferences() {
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  constexpr glacier::Rect viewport{0, 0, 1024, 768};
  Database project("", "", "", false, Database::Purpose::CommandFormatting);
  auto populate = [](auto& rows, const std::string& name) {
    for (int id : {0, 1, 2, 7}) {
      auto& row = rows.emplace_back();
      row.setValid(id != 2);
      row.setId(id);
      row.setName(name + std::to_string(id));
    }
  };

  populate(project.actors.emplace().actorList(), "Actor");
  populate(project.classes.emplace().classes(), "Class");
  populate(project.skills.emplace().skills(), "Skill");
  populate(project.items.emplace().items(), "Item");
  populate(project.weapons.emplace().weapons(), "Weapon");
  populate(project.armors.emplace().armors(), "Armor");
  populate(project.states.emplace().states(), "State");
  populate(project.troops.emplace().troops(), "Troop");
  populate(project.tilesets.emplace().tilesets(), "Tileset");
  populate(project.animations.emplace().animations(), "Animation");
  auto& enemies = project.enemies.emplace().enemies();
  auto& events = project.commonEvents.emplace().events();
  events.resize(8);
  for (int id : {1, 7}) {
    auto& enemy = enemies.emplace_back();
    enemy.setIsValid(true);
    enemy.setId(id);
    enemy.setName(std::format("Enemy{}", id));
    auto& event = events.at(id).emplace();
    event.setId(id);
    event.setName(std::format("Common{}", id));
  }

  editor::EventPageExtras extras;
  editor::EventCommandDialog form;
  form.setSwitchSource(&extras);
  const auto command = [&](EventCode code, Json args) {
    form.open({{"code", magic_enum::enum_integer(code)}, {"parameters", std::move(args)}});
    form.layout(viewport);
  };

  auto open = [&](Json args) {
    form.open({{"code", 111}, {"parameters", std::move(args)}});
    form.layout(viewport);
  };

  auto button = [&](std::string_view id) {
    return dynamic_cast<editor::EllipsisButton*>(form.findChild(id));
  };

  auto selectNext = [&](std::string_view id, std::string_view caption) {
    auto* pick = button(id);
    if (!pick || !pick->isVisible() || !pick->isEnabled() || !pick->text().starts_with("#0001 ") || !pick->text().contains(caption)) {
      return false;
    }

    const auto point = glacier::util::rectCenter(pick->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      form.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
    }

    form.handle({.type = KeyDown}, viewport);
    form.handle({.type = KeyEnter}, viewport);
    return pick->text().starts_with("#0007 ") && pick->text().contains(caption);
  };

  for (const bool mz : {true, false}) {
    if (!testCommandFieldRecords(mz)) {
      return false;
    }

    form.setMZ(mz);
    for (const auto type : {GameDataType::Item, GameDataType::Weapon, GameDataType::Armor, GameDataType::Actor}) {
      const int property = type == GameDataType::Actor ? magic_enum::enum_integer(ActorDataSource::Max_HP) : 99;
      auto args = Json::array(
          {1, 1, magic_enum::enum_integer(VariableControlOperation::Set), magic_enum::enum_integer(VariableControlOperand::Game_Data), magic_enum::enum_integer(type), 1, property, "extra"});
      form.open({{"code", magic_enum::enum_integer(EventCode::Control_Variables)}, {"parameters", args}});
      form.layout(viewport);
      if (form.command().at("parameters") != args || !selectNext("dataIdPicker", magic_enum::enum_name(type))) {
        return false;
      }

      args.at(5) = 7;
      if (form.command().at("parameters") != args) {
        return false;
      }

      const auto* pick = button("dataIdPicker");
      const auto point = glacier::util::rectCenter(pick->geometry());
      for (const auto event : {MouseMove, MouseDown, MouseUp}) {
        form.handle({.type = event, .x = point.x, .y = point.y, .button = 1}, viewport);
      }

      form.handle({.type = KeyUp}, viewport);
      form.handle({.type = KeyEscape}, viewport);
      if (!form.isOpen() || form.command().at("parameters") != args || !pick->text().starts_with("#0007 ")) {
        return false;
      }
    }
  }

  {
    editor::MapState map;
    map.checkpoint({{"events", Json::array({nullptr, {{"name", "Guard"}}, nullptr, {{"name", "Door"}}})}});
    map.actors = {{.id = 0}, {.id = 1}, {.id = 3}};
    form.setRouteContext(&map, {{"id", 1}, {"name", "Sentinel"}}, {});
    form.setTroopMembers({"Bat", "Ogre"});
    const auto openTarget = [&](GameDataType type, int value) {
      const auto args = Json::array({
          1,
          1,
          magic_enum::enum_integer(VariableControlOperation::Set),
          magic_enum::enum_integer(VariableControlOperand::Game_Data),
          magic_enum::enum_integer(type),
          value,
          0,
          "extra",
      });
      form.open({{"code", magic_enum::enum_integer(EventCode::Control_Variables)}, {"parameters", args}});
      form.layout(viewport);
    };

    openTarget(GameDataType::Character, -1);
    auto* target = dynamic_cast<glacier::ComboBox*>(form.findChild("dataTarget"));
    auto* number = dynamic_cast<glacier::SpinBox*>(form.findChild("dataId"));
    if (target == nullptr || number == nullptr || !target->isVisible() || number->isVisible() || target->currentText() != "Player") {
      return false;
    }

    target->setCurrentIndex(1);
    if (target->currentText() != "This Event" || form.command().at("parameters").at(5) != 0) {
      return false;
    }

    target->setCurrentIndex(2);
    if (!target->currentText().contains("Sentinel") || form.command().at("parameters").at(5) != 1) {
      return false;
    }

    target->setCurrentIndex(3);
    if (!target->currentText().contains("Door") || form.command().at("parameters").at(5) != 3) {
      return false;
    }

    openTarget(GameDataType::Character, 2);
    if (!number->isVisible() || number->value() != 2 || form.command().at("parameters").at(5) != 2) {
      return false;
    }

    openTarget(GameDataType::Enemy, 1);
    if (target->currentText() != "#2 Ogre") {
      return false;
    }

    target->setCurrentIndex(0);
    if (target->currentText() != "#1 Bat" || form.command().at("parameters").at(5) != 0) {
      return false;
    }

    openTarget(GameDataType::Party, 1);
    if (!target->currentText().contains("Member #2")) {
      return false;
    }

    openTarget(GameDataType::Party, 123);
    if (!number->isVisible() || number->value() != 123) {
      return false;
    }

    number->setValue(500);
    if (form.command().at("parameters").at(5) != 500 || form.command().at("parameters").back() != "extra") {
      return false;
    }

    target->setCurrentIndex(0);
    if (number->isVisible() || form.command().at("parameters").at(5) != 0) {
      return false;
    }

    const auto combo = [&](std::string_view id) {
      return dynamic_cast<glacier::ComboBox*>(form.findChild(id));
    };

    const auto heart = magic_enum::enum_integer(BalloonIcon::Heart);
    const auto exchange = magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event);
    const auto character = magic_enum::enum_integer(ConditionType::Character);
    const auto down = magic_enum::enum_integer(Direction::Down);
    for (const bool mz : {true, false}) {
      form.setMZ(mz);
      for (const auto effect : {EventCode::Show_Animation, EventCode::Show_Balloon_Icon}) {
        command(effect, {3, 1});
        auto* wait = dynamic_cast<glacier::CheckBox*>(form.findChild("field2"));
        if (wait == nullptr || !wait->isVisible() || wait->isChecked() || form.command().at("parameters") != Json{3, 1}) {
          return false;
        }

        wait->setChecked(true);
        if (form.command().at("parameters") != Json{3, 1, true}) {
          return false;
        }
      }

      command(EventCode::Show_Balloon_Icon, {3, heart, true, "tail"});
      auto* event = combo("field0");
      auto* icon = combo("field1");
      if (event == nullptr || icon == nullptr || event->items().size() != 4 || event->currentText() != "003: Door" || icon->currentText() != "Heart" ||
          icon->items().size() != magic_enum::enum_count<BalloonIcon>()) {
        return false;
      }

      event->setCurrentIndex(2);
      icon->setCurrentIndex(0);
      if (event->currentText() != "001: Sentinel" || form.command().at("parameters") != Json{1, magic_enum::enum_integer(BalloonIcon::Exclamation), true, "tail"}) {
        return false;
      }

      command(EventCode::Show_Balloon_Icon, {3, 12000, false});
      const auto* custom = dynamic_cast<glacier::SpinBox*>(form.findChild("field1"));
      if (custom == nullptr || custom->value() != 12000) {
        return false;
      }

      command(EventCode::Show_Animation, {31, 1, false, "tail"});
      if (event->currentText() != "Event 31") {
        return false;
      }

      event->setCurrentIndex(0);
      if (event->currentText() != "Player" || form.command().at("parameters") != Json{-1, 1, false, "tail"}) {
        return false;
      }

      command(EventCode::Set_Event_Location, {1, exchange, 3, 0, down, "tail"});
      auto* partner = combo("field2");
      if (partner == nullptr || partner->currentText() != "003: Door" || event->items().front() != "This Event" || event->items().size() != 3) {
        return false;
      }

      event->setCurrentIndex(2);
      partner->setCurrentIndex(1);
      if (form.command().at("parameters") != Json{3, exchange, 1, 0, down, "tail"}) {
        return false;
      }

      if (mz) {
        const auto source = magic_enum::enum_integer(LocationSource::Character);
        const auto region = magic_enum::enum_integer(TileType::Region_ID);
        command(EventCode::Get_Location_Info, {1, region, source, -1});
        auto* location = combo("field3");
        if (location == nullptr || location->currentText() != "Player") {
          return false;
        }

        location->setCurrentIndex(3);
        if (form.command().at("parameters") != Json{1, region, source, 3}) {
          return false;
        }
      }

      open({character, 1, down, "tail"});
      auto* choice = dynamic_cast<glacier::ComboBox*>(form.findChild("characterChoice"));
      if (choice == nullptr || !choice->isVisible() || choice->currentText() != "001: Sentinel") {
        return false;
      }

      choice->setCurrentIndex(3);
      if (choice->currentText() != "003: Door" || form.command().at("parameters") != Json{character, 3, down, "tail"}) {
        return false;
      }

      open({character, 2, down, "tail"});
      auto* direction = dynamic_cast<glacier::ComboBox*>(form.findChild("direction"));
      if (direction == nullptr || choice->currentText() != "Event 2") {
        return false;
      }

      direction->setCurrentIndex(1);
      if (form.command().at("parameters") != Json{character, 2, magic_enum::enum_integer(Direction::Left), "tail"}) {
        return false;
      }
    }

    form.setRouteContext(nullptr, {}, {});
    open({character, 3, down});
    const auto* id = dynamic_cast<glacier::SpinBox*>(form.findChild("characterId"));
    if (id == nullptr || !id->isVisible() || id->value() != 3) {
      return false;
    }

    form.setTroopMembers({});
  }

  open({4, 1, 0});
  if (!selectNext("actorIdPicker", "Actor") || form.command()["parameters"] != Json::array({4, 7, 0})) {
    return false;
  }

  if (!button("actorObject2Picker") || !button("actorObject2Picker")->text().empty()) {
    return false;
  }

  int test = 2;
  for (auto name : {"Class", "Skill", "Weapon", "Armor", "State"}) {
    open({4, 1, test, 1});
    if (!selectNext(std::format("actorObject{}Picker", test), name) || form.command()["parameters"] != Json::array({4, 1, test, 7})) {
      return false;
    }

    ++test;
  }

  {
    const auto enemy = magic_enum::enum_integer(ConditionType::Enemy);
    const auto state = magic_enum::enum_integer(EnemyConditionType::State);
    std::vector<std::string> members{"Bat", "Ogre"};
    members.resize(9);
    members.back() = "Wolf";
    form.setTroopMembers(members);
    open({enemy, 8, state, 1, "extra"});
    auto* slot = dynamic_cast<glacier::ComboBox*>(form.findChild("enemyIndex"));
    if (slot == nullptr || !slot->isEnabled() || slot->currentText() != "#9 Wolf") {
      return false;
    }

    slot->setCurrentIndex(1);
    if (slot->currentText() != "#2 Ogre" || form.command().at("parameters") != Json::array({enemy, 1, state, 1, "extra"})) {
      return false;
    }

    form.setTroopMembers({});
    open({enemy, 1000000, state, 1, "extra"});
    if (slot->currentText() != "#1000001" || slot->items().size() != 9 || !selectNext("stateIdPicker", "State") ||
        form.command().at("parameters") != Json::array({enemy, 1000000, state, 7, "extra"})) {
      return false;
    }

    open({magic_enum::enum_integer(ConditionType::Character), 0, magic_enum::enum_integer(Direction::Down)});
    if (slot->isEnabled() || !slot->currentText().empty()) {
      return false;
    }

    extras.setHideDisabledValues(false);
    open({magic_enum::enum_integer(ConditionType::Character), 0, magic_enum::enum_integer(Direction::Down)});
    if (slot->isEnabled() || slot->currentText() != "#1") {
      return false;
    }

    extras.setHideDisabledValues(true);
  }

  open({5, 0, 1, 1});
  if (!selectNext("stateIdPicker", "State") || form.command()["parameters"] != Json::array({5, 0, 1, 7})) {
    return false;
  }

  open({8, 1});
  if (!selectNext("itemIdPicker", "Item") || form.command()["parameters"] != Json::array({8, 7})) {
    return false;
  }

  open({9, 1, true});
  if (!selectNext("weaponIdPicker", "Weapon") || form.command()["parameters"] != Json::array({9, 7, true})) {
    return false;
  }

  open({10, 1, false});
  if (!selectNext("armorIdPicker", "Armor") || form.command()["parameters"] != Json::array({10, 7, false})) {
    return false;
  }

  project.system.emplace().setVariables({"", "Original", "Stored"});
  project.system->setSwitches({"", "Locked", "Unlocked"});
  form.setSwitchSource(nullptr);
  const auto chooseControl = [&](std::string_view name, std::string_view before, std::string_view after) {
    const auto* field = button(name);
    if (!field || !field->isVisible() || !field->isEnabled() || !field->text().contains(before)) {
      return false;
    }

    const auto point = glacier::util::rectCenter(field->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      form.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
    }

    form.handle({.type = KeyDown}, viewport);
    form.handle({.type = KeyEnter}, viewport);
    return field->text().contains(after);
  };

  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    const auto operation = magic_enum::enum_integer(VariableControlOperation::Set);
    const auto variable = magic_enum::enum_integer(VariableControlOperand::Variable);
    command(EventCode::Control_Variables, {1, 1, operation, variable, 1, "tail"});
    if (!chooseControl("chooseVariable", "Original", "Stored") || !chooseControl("pickSwitch", "Original", "Stored") || form.command().at("parameters") != Json{2, 2, operation, variable, 2, "tail"}) {
      return false;
    }

    const auto literal = magic_enum::enum_integer(VariableControlOperand::Constant);
    command(EventCode::Control_Variables, {1, 1, operation, literal, 2});
    if (button("chooseVariable")->isEnabled() || form.command().at("parameters") != Json{1, 1, operation, literal, 2}) {
      return false;
    }

    command(EventCode::Input_Number, {1, 4});
    if (!chooseControl("storeIn", "Original", "Stored") || form.command().at("parameters") != Json{2, 4}) {
      return false;
    }

    command(EventCode::Select_Item, {1, magic_enum::enum_integer(ItemType::Regular_Item)});
    if (!chooseControl("storeIn", "Original", "Stored") || form.command().at("parameters").at(0) != 2) {
      return false;
    }

    const auto condition = magic_enum::enum_integer(ConditionType::Variable);
    const auto other = magic_enum::enum_integer(VariableComparisonSource::Variable);
    const auto compare = magic_enum::enum_integer(VariableComparisonType::EqualTo);
    command(EventCode::Conditional_Branch, {condition, 1, other, 1, compare});
    if (!chooseControl("compareName", "Original", "Stored") || form.command().at("parameters") != Json{condition, 1, other, 2, compare}) {
      return false;
    }

    command(EventCode::Control_Switches, {1, 1, magic_enum::enum_integer(ValueControl::ON)});
    if (!chooseControl("pickSwitch", "Locked", "Unlocked") || form.command().at("parameters").at(0) != 2) {
      return false;
    }
  }

  form.setSwitchSource(&extras);
  extras.refreshObjects([](bool, auto& names) -> editor::ObjectPicker::Commit {
    names = {{1, "Leader"}, {2, "Reserve"}};
    return {};
  });

  project.system->setEquipTypes({"", "Weapon", "Shield", "Head"});
  auto* actor = project.actors->actor(1);
  actor->setClassId(1);
  const auto grant = [&](TraitCode code, int id) {
    auto& trait = actor->traits().emplace_back();
    trait.setCode(code);
    trait.setDataId(id);
  };

  grant(TraitCode::Equip_Armor, 1);
  grant(TraitCode::Equip_Weapon, 1);
  project.armors->armor(1)->setEtypeId(2);
  project.armors->armor(1)->setAtypeId(1);
  project.armors->armor(7)->setEtypeId(3);
  project.armors->armor(7)->setAtypeId(1);
  project.weapons->weapon(1)->setWtypeId(1);
  project.weapons->weapon(7)->setWtypeId(2);

  auto* replacement = project.actors->actor(7);
  if (replacement == nullptr) {
    return false;
  }

  replacement->setCharacterName("Hero");
  replacement->setCharacterIndex(6);
  replacement->setFaceName("Faces");
  replacement->setFaceIndex(4);
  replacement->setBattlerName("Knight");
  project.system->ship().setCharacterName("Transport");
  project.system->ship().setCharacterIndex(5);

  const auto pickImage = [&](std::string_view id, bool cancel) {
    form.layout(viewport);
    const auto* picker = button(id);
    if (picker == nullptr || !picker->isVisible() || !picker->isEnabled()) {
      return false;
    }

    const auto point = glacier::util::rectCenter(picker->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      form.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
    }

    form.handle({.type = KeyHome}, viewport);
    form.handle({.type = cancel ? KeyEscape : KeyEnter}, viewport);
    return form.isOpen();
  };

  for (const bool mz : {false, true}) {
    form.setMZ(mz);
    Json defaults = {7, "", 0, "", 0, ""};
    editor::EventFieldController::useTargetImages(EventCode::Change_Actor_Images, defaults);
    if (defaults != Json{7, "Hero", 6, "Faces", 4, "Knight"}) {
      return false;
    }

    const Json customImages = {1, "Custom", 1, "Portrait", 3, "Soldier", "extra"};
    command(EventCode::Change_Actor_Images, customImages);
    constexpr glacier::Rect imageViewport{.width = 440, .height = 245};
    form.layout(imageViewport);
    auto* imageFields = dynamic_cast<glacier::TableView*>(form.findChild("fields"));
    if (imageFields == nullptr || !imageFields->isVisible()) {
      return false;
    }

    imageFields->setSelectedRow(3);
    form.layout(imageViewport);
    const auto* compactPicker = button("chooseImage");
    if (compactPicker == nullptr || !compactPicker->isVisible()) {
      return false;
    }

    const auto compactPoint = glacier::util::rectCenter(compactPicker->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      form.handle({.type = type, .x = compactPoint.x, .y = compactPoint.y, .button = 1}, imageViewport);
    }

    form.handle({.type = KeyEscape}, imageViewport);
    if (!form.isOpen() || form.command().at("parameters") != customImages) {
      return false;
    }

    if (!pickImage("image3", true) || form.command().at("parameters") != customImages || !selectNext("field0", "Actor") ||
        form.command().at("parameters") != Json{7, "Hero", 6, "Faces", 4, "Knight", "extra"}) {
      return false;
    }

    if (!pickImage("image3", false) || form.command().at("parameters") != Json{7, "Hero", 6, "", 0, "Knight", "extra"} || !pickImage("image5", false) ||
        form.command().at("parameters") != Json{7, "Hero", 6, "", 0, "", "extra"} || !pickImage("image1", false) || form.command().at("parameters") != Json{7, "", 0, "", 0, "", "extra"}) {
      return false;
    }

    constexpr int boat = magic_enum::enum_integer(VehicleType::Boat);
    constexpr int ship = magic_enum::enum_integer(VehicleType::Ship);
    command(EventCode::Change_Vehicle_Image, {boat, "Custom", 2, "extra"});
    auto* vehicle = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    if (vehicle == nullptr || form.command().at("parameters") != Json{boat, "Custom", 2, "extra"}) {
      return false;
    }

    vehicle->setCurrentIndex(ship);
    if (form.command().at("parameters") != Json{ship, "Transport", 5, "extra"} || !pickImage("image1", false) || form.command().at("parameters") != Json{ship, "", 0, "extra"}) {
      return false;
    }

    const auto pickVariables = [&](EventCode code, Json args, std::initializer_list<std::size_t> indices) {
      command(code, args);
      for (const auto index : indices) {
        // Move Picture reserves the image name operand without displaying it.
        const auto row = code == EventCode::Move_Picture ? index - 1 : index;
        const auto* picker = button(std::format("field{}", row));
        if (!picker || !picker->isVisible() || !picker->text().contains("Leader")) {
          return false;
        }

        const auto point = glacier::util::rectCenter(picker->geometry());
        for (const auto type : {MouseMove, MouseDown, MouseUp}) {
          form.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, viewport);
        }

        form.handle({.type = KeyDown}, viewport);
        form.handle({.type = KeyEnter}, viewport);
        form.layout(viewport);
        args.at(index) = 2;
        if (!picker->text().contains("Reserve") || form.command().at("parameters") != args) {
          return false;
        }
      }

      return true;
    };

    const int byVariable = magic_enum::enum_integer(TransferMode::Variable_Designation);
    const int facing = magic_enum::enum_integer(Direction::Down);
    const int region = magic_enum::enum_integer(TileType::Region_ID);
    if (!pickVariables(EventCode::Transfer_Player, {byVariable, 1, 1, 1, facing, magic_enum::enum_integer(Fade::White), "extension"}, {1, 2, 3}) ||
        !pickVariables(EventCode::Set_Vehicle_Location, {magic_enum::enum_integer(VehicleType::Ship), byVariable, 1, 1, 1}, {2, 3, 4}) ||
        !pickVariables(EventCode::Set_Event_Location, {0, byVariable, 1, 1, facing}, {2, 3}) ||
        !pickVariables(EventCode::Get_Location_Info, {1, region, magic_enum::enum_integer(LocationSource::Designation_with_variables), 1, 1}, {0, 3, 4})) {
      return false;
    }

    if (mz && !pickVariables(EventCode::Get_Location_Info, {1, region, magic_enum::enum_integer(LocationSource::Character), -1, 0}, {0})) {
      return false;
    }

    const int position = magic_enum::enum_integer(PictureDesignationSource::Designation_with_variables);
    const int origin = magic_enum::enum_integer(PictureOrigin::Center);
    const int blend = magic_enum::enum_integer(Blend::Additive);
    Json move = {2, 0, origin, position, 1, 1, 125, 100, 200, blend, 60, true};
    if (mz) {
      move.push_back(magic_enum::enum_integer(PictureEasing::SlowStartAndEnd));
    }

    if (!pickVariables(EventCode::Move_Picture, move, {4, 5}) || !pickVariables(EventCode::Show_Picture, {2, "Lantern", origin, position, 1, 1, 100, 100, 255, blend}, {4, 5})) {
      return false;
    }

    auto* image = dynamic_cast<glacier::PushButton*>(form.findChild("chooseImage"));
    if (image == nullptr || !image->isVisible()) {
      return false;
    }

    image->click();
    form.handle({.type = KeyHome}, viewport);
    form.handle({.type = KeyEscape}, viewport);
    if (!form.isOpen() || form.command().at("parameters") != Json{2, "Lantern", origin, position, 2, 2, 100, 100, 255, blend}) {
      return false;
    }

    image->click();
    form.handle({.type = KeyHome}, viewport);
    form.handle({.type = KeyEnter}, viewport);
    if (form.command().at("parameters") != Json{2, "", origin, position, 2, 2, 100, 100, 255, blend}) {
      return false;
    }

    command(EventCode::Show_Picture, {2, "Lantern", origin, magic_enum::enum_integer(PictureDesignationSource::Direct_designation), -50, -30, 100, 100, 255, blend});
    const auto* horizontal = dynamic_cast<glacier::SpinBox*>(form.findChild("field4"));
    const auto* vertical = dynamic_cast<glacier::SpinBox*>(form.findChild("field5"));
    if (horizontal == nullptr || vertical == nullptr || horizontal->value() != -50 || vertical->value() != -30) {
      return false;
    }

    command(EventCode::Set_Event_Location, {0, magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event), 4, 0, facing});
    if (dynamic_cast<glacier::SpinBox*>(form.findChild("field2")) == nullptr) {
      return false;
    }

    command(EventCode::Transfer_Player, {magic_enum::enum_integer(TransferMode::Direct), 1, 0, 0, facing, magic_enum::enum_integer(Fade::Black)});
    for (const auto* const field : {"field1", "field2", "field3"}) {
      if (dynamic_cast<glacier::SpinBox*>(form.findChild(field)) == nullptr) {
        return false;
      }
    }

    command(EventCode::Change_Equipment, {1, 2, 1, "extension"});
    auto* slot = button("field1");
    auto* equipment = button("field2");
    ChangeEquipmentCommand change(0, Json{1, 2, 1});
    if (slot == nullptr || equipment == nullptr || !slot->text().contains("Shield") || !equipment->text().contains("Armor1") || !change.hasReference(1, SearchType::Armors) ||
        change.hasReference(1, SearchType::Weapons)) {
      return false;
    }

    const auto pickEquipment = [&](editor::EllipsisButton* pick, glacier::render::InputEventType key) {
      pick->click();
      form.handle({.type = key}, viewport);
      form.handle({.type = KeyEnter}, viewport);
      form.layout(viewport);
    };

    pickEquipment(equipment, KeyUp);
    if (!equipment->text().contains("None") || form.command().at("parameters") != Json{1, 2, 0, "extension"}) {
      return false;
    }

    pickEquipment(slot, KeyDown);
    pickEquipment(equipment, KeyDown);
    if (!slot->text().contains("Head") || !equipment->text().contains("Armor7") || form.command().at("parameters") != Json{1, 3, 7, "extension"}) {
      return false;
    }

    grant(TraitCode::Slot_Type, magic_enum::enum_integer(SlotType::Dual_Wield));
    command(EventCode::Change_Equipment, {1, 2, 1});
    if (!slot->text().contains("Weapon") || !equipment->text().contains("Weapon1") || !change.stringRep(project, false).contains("Weapon = Weapon1") || !change.hasReference(1, SearchType::Weapons) ||
        change.hasReference(1, SearchType::Armors)) {
      return false;
    }

    pickEquipment(equipment, KeyUp);
    equipment->click();
    form.handle({.type = KeyDown}, viewport);
    grant(TraitCode::Seal_Equip, 1);
    form.handle({.type = KeyEnter}, viewport);
    if (form.command().at("parameters") != Json{1, 2, 0}) {
      return false;
    }

    actor->traits().pop_back();
    actor->traits().pop_back();
    command(EventCode::Change_Equipment, {1, 2, 778, "extra"});
    equipment->click();
    form.handle({.type = KeyEnter}, viewport);
    if (form.command().at("parameters") != Json{1, 2, 778, "extra"}) {
      return false;
    }

    command(EventCode::Common_Event, {1, "extension"});
    if (!selectNext("field0", "Common") || form.command().at("parameters") != Json{7, "extension"}) {
      return false;
    }

    form.setTroopMembers({"Bat", "Ogre"});
    const auto checkMember = [&](EventCode code, Json args, bool entireTroop) {
      command(code, args);
      auto* target = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
      if (target == nullptr || target->currentText() != "#2 Ogre") {
        return false;
      }

      target->setCurrentIndex(0);
      args.front() = entireTroop ? -1 : 0;
      return target->currentText() == (entireTroop ? "Entire Troop" : "#1 Bat") && form.command().at("parameters") == args;
    };

    {
      if (!checkMember(EventCode::Change_Enemy_HP, {1, 0, 0, 20, false, "extension"}, true) || !checkMember(EventCode::Change_Enemy_MP, {1, 0, 0, 20, "extension"}, true) ||
          !checkMember(EventCode::Change_Enemy_TP, {1, 0, 0, 20, "extension"}, true) || !checkMember(EventCode::Change_Enemy_State, {1, 0, 1, "extension"}, true) ||
          !checkMember(EventCode::Enemy_Recover_All, {1, "extension"}, true) || !checkMember(EventCode::Enemy_Appear, {1, "extension"}, false) ||
          !checkMember(EventCode::Enemy_Transform, {1, 1, "extension"}, false) || !checkMember(EventCode::Show_Battle_Animation, {1, 1, false, "extension"}, false)) {
        return false;
      }

      command(EventCode::Enemy_Recover_All, {1000000, "extension"});
      auto* orphan = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
      if (orphan == nullptr || orphan->currentText() != "#1000001" || orphan->items().size() != 10) {
        return false;
      }

      orphan->setCurrentIndex(1);
      if (form.command().at("parameters") != Json{0, "extension"}) {
        return false;
      }

      command(EventCode::Show_Battle_Animation, {-1, 1, false, "extension"});
      const auto* target = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
      if (target == nullptr || target->currentText() != "Entire Troop" || form.command().at("parameters") != Json{-1, 1, false, "extension"}) {
        return false;
      }

      command(EventCode::Show_Battle_Animation, {1, 1, true, "extension"});
      target = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
      auto* all = dynamic_cast<glacier::CheckBox*>(form.findChild("field2"));
      if (target == nullptr || all == nullptr || target->isEnabled() || !target->currentText().empty()) {
        return false;
      }

      all->setChecked(false);
      if (!target->isEnabled() || target->currentText() != "#2 Ogre" || form.command().at("parameters") != Json{1, 1, false, "extension"}) {
        return false;
      }

      extras.setHideDisabledValues(false);
      command(EventCode::Show_Battle_Animation, {1, 1, true, "extension"});
      if (target->isEnabled() || target->currentText() != "#2 Ogre") {
        return false;
      }

      extras.setHideDisabledValues(true);
      const auto enemy = magic_enum::enum_integer(SubjectComparisonSource::Enemy);
      const auto actorId = magic_enum::enum_integer(SubjectComparisonSource::Actor);
      command(EventCode::Force_Action, {enemy, 1, 1, -1, "extension"});
      auto* subject = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
      auto* member = dynamic_cast<glacier::ComboBox*>(form.findChild("field1"));
      if (subject == nullptr || member == nullptr || member->currentText() != "#2 Ogre") {
        return false;
      }

      member->setCurrentIndex(0);
      subject->setCurrentIndex(actorId);
      subject->setCurrentIndex(enemy);
      if (member->currentText() != "#1 Bat" || form.command().at("parameters") != Json{enemy, 0, 1, -1, "extension"}) {
        return false;
      }
    }

    command(EventCode::Change_Enemy_HP, {1, 0, 0, 20, false, "extension"});
    constexpr glacier::Rect compact{.width = 440, .height = 245};
    form.layout(compact);
    auto* fields = dynamic_cast<glacier::TableView*>(form.findChild("fields"));
    if (fields == nullptr || !fields->isVisible()) {
      return false;
    }

    fields->setSelectedRow(0);
    const auto* choices = dynamic_cast<glacier::ListWidget*>(form.findChild("options"));
    if (choices == nullptr || !choices->isVisible() || choices->currentText() != "#2 Ogre" || fields->cellText(0, 1) != "#2 Ogre") {
      return false;
    }

    form.layout(compact);
    auto point = glacier::util::rectCenter(choices->geometry());
    point.y = choices->geometry().y + (choices->rowHeight() * 0.5F);
    form.handle({.type = MouseMove, .x = point.x, .y = point.y}, compact);
    form.handle({.type = MouseWheel, .y = 1}, compact);
    for (const auto type : {MouseDown, MouseUp}) {
      form.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, compact);
    }

    if (form.command().at("parameters") != Json{-1, 0, 0, 20, false, "extension"} || fields->cellText(0, 1) != "Entire Troop") {
      return false;
    }

    std::vector<std::string> formation(9);
    formation.back() = "Dragon";
    form.setTroopMembers(formation);
    command(EventCode::Enemy_Appear, {8});
    const auto* ninth = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    if (ninth == nullptr || ninth->currentText() != "#9 Dragon" || form.command().at("parameters") != Json{8}) {
      return false;
    }

    form.setTroopMembers({});
    command(EventCode::Enemy_Appear, {8});
    const auto* numeric = dynamic_cast<glacier::SpinBox*>(form.findChild("field0"));
    if (numeric == nullptr || numeric->value() != 8) {
      return false;
    }

    command(EventCode::Enemy_Transform, {2, 1, "extension"});
    if (!selectNext("field1", "Enemy") || form.command().at("parameters") != Json{2, 7, "extension"}) {
      return false;
    }

    command(EventCode::Show_Animation, {-1, 1, true});
    if (!selectNext("field1", "Animation") || form.command().at("parameters") != Json{-1, 7, true}) {
      return false;
    }

    command(EventCode::Show_Battle_Animation, {2, 1, true});
    if (!selectNext("field1", "Animation") || form.command().at("parameters") != Json{2, 7, true}) {
      return false;
    }

    command(EventCode::Change_Tileset, {1, "extra"});
    if (!selectNext("field0", "Tileset") || form.command().at("parameters") != Json{7, "extra"}) {
      return false;
    }

    const int direct = magic_enum::enum_integer(BattleProcessType::Direct_designation);
    const int indirect = magic_enum::enum_integer(BattleProcessType::Designation_with_variables);
    const int randomEncounter = magic_enum::enum_integer(BattleProcessType::Same_as_random_encounter);
    command(EventCode::Battle_Processing, {direct, 1, true, false, "extra"});
    auto* encounter = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    if (encounter == nullptr || !selectNext("field1", "Troop") || form.command().at("parameters") != Json{direct, 7, true, false, "extra"}) {
      return false;
    }

    encounter->setCurrentIndex(indirect);
    form.layout(viewport);
    auto* battleTarget = button("field1");
    if (battleTarget == nullptr || !battleTarget->text().contains("Leader")) {
      return false;
    }

    battleTarget->click();
    form.handle({.type = KeyDown}, viewport);
    form.handle({.type = KeyEnter}, viewport);
    if (!battleTarget->text().contains("Reserve") || form.command().at("parameters") != Json{indirect, 2, true, false, "extra"}) {
      return false;
    }

    encounter->setCurrentIndex(randomEncounter);
    form.layout(viewport);
    if (battleTarget->isVisible() || form.command().at("parameters") != Json{randomEncounter, 2, true, false, "extra"}) {
      return false;
    }

    encounter->setCurrentIndex(direct);
    if (!battleTarget->text().contains("Troop7") || form.command().at("parameters") != Json{direct, 7, true, false, "extra"}) {
      return false;
    }

    encounter->setCurrentIndex(indirect);
    if (!battleTarget->text().contains("Reserve") || form.command().at("parameters") != Json{indirect, 2, true, false, "extra"}) {
      return false;
    }

    command(EventCode::Battle_Processing, {randomEncounter, 0, false, true});
    encounter->setCurrentIndex(direct);
    if (!battleTarget->text().contains("Troop1") || form.command().at("parameters") != Json{direct, 1, false, true}) {
      return false;
    }

    encounter->setCurrentIndex(randomEncounter);
    if (form.command().at("parameters") != Json{randomEncounter, 0, false, true}) {
      return false;
    }

    const int fixed = magic_enum::enum_integer(ActorComparisonSource::Fixed);
    const int variable = magic_enum::enum_integer(ActorComparisonSource::Variable);
    command(EventCode::Change_HP, {fixed, 0, 0, 0, 9, false, "extension"});
    auto* source = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    auto* target = button("field1");
    if (source == nullptr || target == nullptr || !target->text().contains("Entire Party")) {
      return false;
    }

    const auto choose = [&](glacier::render::InputEventType key) {
      target->click();
      form.handle({.type = key}, viewport);
      form.handle({.type = KeyEnter}, viewport);
      form.layout(viewport);
    };

    choose(KeyDown);
    if (!target->text().contains("Actor1") || form.command().at("parameters").at(1) != 1) {
      return false;
    }

    choose(KeyUp);
    source->setCurrentIndex(variable);
    form.layout(viewport);
    choose(KeyDown);
    if (!target->text().contains("Reserve") || form.command().at("parameters") != Json{variable, 2, 0, 0, 9, false, "extension"}) {
      return false;
    }

    source->setCurrentIndex(fixed);
    if (!target->text().contains("Entire Party") || form.command().at("parameters").at(1) != 0) {
      return false;
    }

    source->setCurrentIndex(variable);
    if (!target->text().contains("Reserve") || form.command().at("parameters").at(1) != 2) {
      return false;
    }

    form.setSwitchSource(nullptr);
    command(EventCode::Change_HP, {variable, 1, 0, 0, 9, false});
    if (!target->text().contains("Original")) {
      return false;
    }

    choose(KeyDown);
    if (!target->text().contains("Stored") || form.command().at("parameters").at(1) != 2) {
      return false;
    }

    form.setSwitchSource(&extras);
    const int custom = magic_enum::enum_integer(PriceType::Specific);
    const int item = magic_enum::enum_integer(ShopType::Item);
    command(EventCode::Shop_Processing, {item, 1, custom, 700, true, "extension"});
    auto* type = dynamic_cast<glacier::ComboBox*>(form.findChild("field0"));
    if (type == nullptr) {
      return false;
    }

    for (const auto kind : {ShopType::Item, ShopType::Weapon, ShopType::Armor}) {
      const int index = magic_enum::enum_integer(kind);
      type->setCurrentIndex(index);
      form.layout(viewport);
      if (!selectNext("field1", magic_enum::enum_name(kind)) || form.command().at("parameters") != Json{index, 7, custom, 700, true, "extension"}) {
        return false;
      }
    }

    command(EventCode::Name_Input_Processing, {1, 8});
    if (!selectNext("field0", "Actor") || form.command().at("parameters") != Json{7, 8}) {
      return false;
    }

    command(EventCode::Change_Class, {1, 1, true});
    if (!selectNext("field0", "Actor") || !selectNext("field1", "Class") || form.command().at("parameters") != Json{7, 7, true}) {
      return false;
    }

    command(EventCode::Shop_Processing, {item, 12457, custom, 600, false});
    auto* missing = button("field1");
    if (missing == nullptr || !missing->text().contains("12457")) {
      return false;
    }

    missing->click();
    form.handle({.type = KeyEscape}, viewport);
    if (!form.isOpen() || form.command().at("parameters") != Json{item, 12457, custom, 600, false}) {
      return false;
    }

    missing->click();
    command(EventCode::Shake_Screen, {3, 8, 24, false});
    if (dynamic_cast<glacier::SpinBox*>(form.findChild("field1")) == nullptr || form.command().at("parameters") != Json{3, 8, 24, false}) {
      return false;
    }
  }

  // An unresolved pasted reference remains selectable. A stale picker may not write a vanished ID.
  open({8, 45, "extra"});
  button("itemIdPicker")->click();
  form.handle({.type = KeyEnter}, viewport);
  if (form.command()["parameters"] != Json::array({8, 45, "extra"})) {
    return false;
  }

  open({8, 1});
  button("itemIdPicker")->click();
  form.handle({.type = KeyDown}, viewport);
  project.items.reset();
  form.handle({.type = KeyEnter}, viewport);
  if (form.command()["parameters"] != Json::array({8, 1}) || button("itemIdPicker")->isVisible()) {
    return false;
  }

  open({4, 1, 1, "Hero"});
  auto* actorName = dynamic_cast<glacier::LineEdit*>(form.findChild("actorName"));
  if (!actorName) {
    return false;
  }

  const auto rect = actorName->geometry();
  form.handle({.type = MouseDown, .x = rect.x + 10, .y = rect.y + 10, .button = 1}, viewport);
  form.handle({.type = TextInput, .text = "!"}, viewport);
  return form.command()["parameters"] == Json::array({4, 1, 1, "Hero!"});
}
