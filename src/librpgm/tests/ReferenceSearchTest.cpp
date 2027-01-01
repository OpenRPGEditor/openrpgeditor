#include "Database/ReferenceSearch.hpp"
#include "Database/Class.hpp"
#include "Database/Classes.hpp"
#include "Database/ColorFormatter.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommonEvent.hpp"
#include "Database/CommonEvents.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EditStamp.hpp"
#include "Database/Event.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/BattleProcessing.hpp"
#include "Database/EventCommands/ChangeEquipment.hpp"
#include "Database/EventCommands/ChangeHP.hpp"
#include "Database/EventCommands/ChangeTileset.hpp"
#include "Database/EventCommands/Comment.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlSwitches.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/EventCommands/End.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/EventCommands/FlashScreen.hpp"
#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/JumpToLabel.hpp"
#include "Database/EventCommands/Label.hpp"
#include "Database/EventCommands/MovementRoute/Script.hpp"
#include "Database/EventCommands/MovePicture.hpp"
#include "Database/EventCommands/PlaySE.hpp"
#include "Database/EventCommands/Script.hpp"
#include "Database/EventCommands/SetEventLocation.hpp"
#include "Database/EventCommands/SetMovementRoute.hpp"
#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/EventCommands/SetWeatherEffect.hpp"
#include "Database/EventCommands/ShakeScreen.hpp"
#include "Database/EventCommands/ShopProcessing.hpp"
#include "Database/EventCommands/ShowAnimation.hpp"
#include "Database/EventCommands/ShowBalloonIcon.hpp"
#include "Database/EventCommands/ShowBattleAnimation.hpp"
#include "Database/EventCommands/ShowChoice.hpp"
#include "Database/EventCommands/ShowPicture.hpp"
#include "Database/EventCommands/ShowText.hpp"
#include "Database/EventCommands/TintPicture.hpp"
#include "Database/EventCommands/TintScreen.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Database/EventCommands/Wait.hpp"
#include "Database/EventPage.hpp"
#include "Database/Globals.hpp"
#include "Database/MovementRoute.hpp"
#include "Database/ReferenceCatalogue.hpp"
#include "Database/SearchResult.hpp"
#include "Database/Serializable/FileQueue.hpp"
#include "Database/TrackedVector.hpp"
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <print>
#include <string>
#include <unordered_map>
#include <variant>

namespace {
int failures{};

void check(bool ok, const char* message) {
  if (!ok) {
    std::println("{}", message);
    ++failures;
  }
}

void eventEntries() {
  using Json = nlohmann::ordered_json;
  using Index = ReferenceSearchData;
  const auto stamp = EditStamp::current();
  const Json end = {{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", Json::array()}};
  const auto list = Json::array({nullptr, end});
  const Json conditions = {{"actorValid", true}, {"actorId", 3}, {"switch2Valid", true}, {"switch2Id", 7}, {"variableValid", false}, {"variableId", 5}};
  const Json page = {{"conditions", conditions}, {"list", list}};
  const Json row = {{"id", 9}, {"name", "Gate"}, {"x", 5}, {"y", 6}, {"pages", Json::array({nullptr, page})}};
  Index::Events events;
  Index::indexEvent(events, 3, row, true);
  check(events.size() == 1 && events.contains(3) && events.at(3).id() == 3 && events.at(3).pages().empty(), "Name search uses map slots and skips page decoding");
  Index::indexEvent(events, 3, row, false);
  const auto& event = events.at(3);
  check(event.name() == "Gate" && event.x() == 5 && event.y() == 6 && event.pageCount() == 2, "Keep coordinates and missing page slots");
  check(event.isConditionalReference(7, SearchType::Switch).contains(1) && event.isConditionalReference(3, SearchType::Actor).contains(1) &&
            event.isConditionalReference(5, SearchType::Variable).empty(),
        "Only enabled page conditions are searchable");

  CommonEvents common;
  common.events().resize(4);
  const Json bell = {{"name", "Bell"}, {"switchId", 7}, {"trigger", magic_enum::enum_integer(CommonEventTriggerType::Parallel)}, {"list", list}};
  Index::indexCommon(common, 3, bell, true);
  check(common.event(3) != nullptr && common.event(3)->name() == "Bell" && common.event(3)->commands().empty(), "Missing common event ID falls back to its slot");
  Index::indexCommon(common, 3, bell, false);
  auto* trigger = common.event(3);
  check(trigger != nullptr && trigger->hasReference(7, SearchType::Switch), "Index the parallel common event trigger");
  if (trigger != nullptr) {
    const auto& commands = trigger->commands();
    check(commands.size() == 2 && !commands.front() && commands.back(), "Keep the missing command slot before the end marker");
  }

  {
    const EditStamp::Loading loading;
    const auto copy = event.clone();
    const auto& listCopy = copy.pages().at(1).list();
    check(listCopy.size() == 2 && !listCopy.front() && listCopy.back() && listCopy.back() != event.pages().at(1).list().back(), "Clone an indexed page without shifting command slots");
    if (trigger != nullptr) {
      const auto copied = trigger->clone();
      check(copied.commands().size() == 2 && !copied.commands().front() && copied.commands().back() && copied.commands().back() != trigger->commands().back(), "Clone sparse common commands");
    }

    EventPage routed;
    routed.moveRoute().list().push_back(nullptr);
    const auto routeCopy = routed.clone();
    check(routeCopy.moveRoute().list().size() == 1 && !routeCopy.moveRoute().list().front(), "Preserve a missing move route command");
  }

  Index::indexCommon(common, 3, nullptr, false);
  Index::indexEvent(events, 3, nullptr, false);
  check(events.empty() && common.event(3) == nullptr && EditStamp::current() == stamp, "Removing an indexed row leaves the project clean");

  std::map<int, std::string> names;
  Index::indexNames(names, SearchType::Actor, Json::array({nullptr, row}));
  check(names.size() == 1 && names.at(1) == "Gate", "Imported actors use slots");
  Index::indexNames(names, SearchType::ConditionSwitchOFF, Json{{"switches", Json::array({"", "Door"})}});
  check(names.size() == 1 && names.at(1) == "Door", "Switch names come from the System list");
}

void reindexProperties() {
  using Json = nlohmann::ordered_json;
  using Index = ReferenceSearchData;
  const auto database = std::make_shared<Database>("", "", "");
  const auto data = std::make_shared<Index>();
  data->owner = database;
  const auto items = std::make_shared<Index::Records>();
  const auto classes = std::make_shared<Index::Records>();
  data->records.emplace(SpecialDataParent::Items, items);
  data->records.emplace(SpecialDataParent::Classes, classes);
  ReferenceSearch search(data);
  const auto stamp = EditStamp::current();

  const Json cure{{"code", magic_enum::enum_integer(EffectCode::Remove_State)}, {"dataId", 7}};
  const Json resist{{"code", magic_enum::enum_integer(TraitCode::State_Resist)}, {"dataId", 7}};
  const Json item{{"id", 73}, {"name", "Cure"}, {"effects", Json::array({nullptr, cure})}};
  const int id = Index::recordId(SearchType::Items, item, 3);
  Index::indexRecord(*items, SpecialDataParent::Items, id, item);
  Index::indexRecord(*classes, SpecialDataParent::Classes, 5, Json{{"traits", Json::array({resist})}});
  search.findAllReferences(7, SearchType::State);
  const auto& hits = search.getEffects();
  check(hits.size() == 1 && hits.front().getParentId() == 73 && hits.front().getDataId() == 1 && hits.front().property(7, SearchType::State), "Preserve imported ID and sparse effect position");
  check(search.getTraits().size() == 1, "Index the original trait");

  Index::indexRecord(*items, SpecialDataParent::Items, id, Json{{"effects", Json::array({cure, nullptr})}});
  Index::indexRecord(*classes, SpecialDataParent::Classes, 5, Json{{"traits", Json::array({Json::object()})}});
  search.findAllReferences(7, SearchType::State);
  check(hits.size() == 1 && hits.front().getDataId() == 0, "A moved effect must not match its old slot");
  check(search.getTraits().empty(), "Incomplete traits must not retain old references");

  Index::indexRecord(*items, SpecialDataParent::Items, id, Json{{"effects", Json::array()}});
  Index::indexRecord(*classes, SpecialDataParent::Classes, 5, nullptr);
  search.findAllReferences(7, SearchType::State);
  check(items->empty() && classes->empty() && hits.empty() && search.getTraits().empty(), "Drop empty and removed records from the reference index");

  const Json skill{{"level", 12}, {"skillId", 7}};
  const Json job{{"name", "Mage"}, {"learnings", Json::array({nullptr, skill, Json{{"skillId", 7.5}}, skill})}};
  Index::indexRecord(*classes, SpecialDataParent::Classes, 5, job);
  search.findAllReferences(7, SearchType::Skill);
  const auto& learned = search.getLearnings();
  check(search.totalSize() == 2 && learned.size() == 2 && learned.front().getDataId() == 1 && learned.back().getDataId() == 3, "Find both learned skills at their original slots");
  const auto first = learned.front().forNavigation();
  const auto field = first.property(7, SearchType::Skill);
  const auto* row = field ? std::get_if<ReferenceSearchData::Learning>(&field->code) : nullptr;
  check(row != nullptr && row->level == 12 && !first.property(7, SearchType::State), "Show the learning level without treating a skill as a state");
  Index::indexRecord(*classes, SpecialDataParent::Classes, 5, Json::object());
  check(!first.property(7, SearchType::Skill), "Drop a stale learning");
  search.findAllReferences(7, SearchType::State);
  check(learned.empty(), "Clear skill results when changing target types");
  check(EditStamp::current() == stamp, "Reindexing properties leaves the project clean");
}

void loadedLearnings() {
  const auto database = std::make_shared<Database>("", "", "");
  auto& job = database->classes.emplace().classes().emplace_back();
  job.setId(5);
  job.setName("Mage");
  job.setValid(true);
  Class::Learning skill;
  skill.setLevel(12);
  skill.setSkillId(7);
  job.setLearnings({skill});
  ReferenceSearch search;
  search.findAllReferences(7, SearchType::Skill);
  const auto& hits = search.getLearnings();
  check(hits.size() == 1 && hits.front().getParentId() == 5 && ReferenceSearch::matches(hits.front(), 7, SearchType::Skill), "Find a skill in a loaded class");
  skill.setSkillId(8);
  job.setLearnings({skill});
  check(hits.size() == 1 && !ReferenceSearch::matches(hits.front(), 7, SearchType::Skill), "Reject a replaced skill in the same slot");
  search.findAllReferences("Mage", SearchType::EventName);
  check(hits.empty(), "Clear class hits on text queries");
}

void recordEntries() {
  using Json = nlohmann::ordered_json;
  using rpgm::references::hasEntry;
  const auto traits = Json::array({nullptr, Json::object()});
  const auto rows = Json::array({nullptr, Json{{"traits", traits}}, nullptr, Json{{"id", 1}, {"traits", traits}}});
  check(hasEntry(rows, rpgm::files::CLASSES, 1, 1), "Keep the original trait slot on an imported class without an ID");
  check(!hasEntry(rows, rpgm::files::CLASSES, 2, 1) && !hasEntry(rows, rpgm::files::CLASSES, 3, 1), "Reject a missing record or a mismatched ID");
  check(!hasEntry(rows, rpgm::files::SKILLS, 1, 1), "Skill references must use effects");
  check(!hasEntry(rows, rpgm::files::TROOPS, 1, 1), "A custom traits field does not make a troop a trait catalogue");
}

void commands() {
  ChangeHPCommand hp;
  hp.value = hp.quantity = 7;
  check(hp.hasReference(7, SearchType::Actor) && !hp.hasReference(7, SearchType::Variable), "Constant is not a variable");
  hp.comparison = ActorComparisonSource::Variable;
  hp.quantitySource = QuantityChangeSource::Variable;
  check(hp.setReference(7, 15, SearchType::Variable) && hp.value == 15 && hp.quantity == 15 && hp.isModified(), "Remap both variable operands");
  check(!hp.setReference(15, 15, SearchType::Variable), "No-op remaps do not report edits");
  ControlSwitches switches;
  switches.start = 3;
  switches.end = 7;
  check(switches.hasReference(3, SearchType::Switch) && switches.hasReference(7, SearchType::Switch) && switches.hasReference(5, SearchType::Range) && !switches.hasReference(1, SearchType::Range),
        "Inclusive switch range");
  check(!switches.setReference(5, 20, SearchType::Switch) && switches.start == 3 && switches.end == 7, "Preserve non-splittable ranges");
  switches.start = 7;
  check(switches.setReference(7, 11, SearchType::Switch) && switches.start == 11 && switches.end == 11, "Remap both ends of a singleton");
  ShowPictureCommand picture;
  picture.number = picture.value1 = picture.value2 = 7;
  picture.type = PictureDesignationSource::Designation_with_variables;
  check(picture.setReference(7, 11, SearchType::Variable) && picture.value1 == 11 && picture.value2 == 11 && picture.number == 7, "Picture coordinates are independent of its ID");
  BattleProcessingCommand battle;
  battle.id = 7;
  check(battle.setReference(7, 8, SearchType::Troop) && battle.id == 8, "Direct battle troop");
  battle.type = BattleProcessType::Designation_with_variables;
  check(!battle.hasReference(8, SearchType::Troop) && battle.hasReference(8, SearchType::Variable), "Variable target");
  battle.type = BattleProcessType::Same_as_random_encounter;
  check(!battle.hasReference(8, SearchType::Troop) && !battle.hasReference(8, SearchType::Variable), "Ignore random encounter operand");
  ChangeTilesetCommand tiles;
  tiles.tileset = 7;
  check(tiles.setReference(7, 8, SearchType::Tileset) && tiles.tileset == 8, "Change tileset reference");

  ChangeEquipmentCommand equip;
  equip.equipment = 7;
  equip.equipType = 1;
  check(!equip.setReference(7, 8, SearchType::Armors) && equip.setReference(7, 8, SearchType::Weapons), "Respect equipment kind");
  ShopProcessingCommand shop;
  shop.id = 7;
  shop.type = ShopType::Item;
  shop.goods.emplace_back(nullptr);
  auto good = std::make_shared<ShopProcessingGoodCommand>();
  good->type = ShopType::Armor;
  good->id = 7;
  shop.goods.push_back(good);
  check(shop.hasReference(7, SearchType::Armors) && shop.setReference(7, 44, SearchType::Armors) && shop.id == 7 && good->id == 44, "Typed shop children");
  ShowTextCommand message;
  auto line = std::make_shared<NextTextCommand>();
  line->text = "door door";
  message.text = {nullptr, line};
  check(message.hasStringReference("door", SearchType::Text) && message.setStringReference("door", "gate", SearchType::Text) && line->text == "gate gate", "Replace repeated dialogue");
  check(!message.setStringReference("", "x", SearchType::Text), "Reject empty needle");
  WhenSelectedCommand branch;
  branch.choice = "Jump";
  check(!branch.hasStringReference("Fly", SearchType::Text) && branch.setStringReference("Jump", "Fly", SearchType::Text) && branch.choice == "Fly", "Choice labels");
  PlaySECommand audio;
  audio.audio.setName("Bell3");
  check(audio.hasStringReference("Bell", SearchType::Audio) && audio.setStringReference("Bell", "Door", SearchType::Audio) && audio.audio.name() == "Door3", "Partial audio name");
  ScriptCommand script;
  script.script = "$gameVariables.value(70); '$gameVariables.value(7)'; // $gameVariables.value(7)";
  check(!script.hasReference(7, SearchType::Variable), "Literal number boundaries, quoted strings, comments");
  auto next = std::make_shared<NextScriptCommand>();
  next->script = "$gameVariables.setValue( 7, $gameVariables.value(7));";
  script.moreScript = {nullptr, next};
  check(script.hasReference(7, SearchType::Variable) && script.setReference(7, 17, SearchType::Variable) && next->script == "$gameVariables.setValue( 17, $gameVariables.value(17));",
        "Script child without database");
  check(script.setStringReference("17", "42", SearchType::Script) && next->script.contains("value(42)"), "Script text replacement");
}

void scriptReferences() {
  ScriptCommand command;
  command.script = "// $gameVariables.value(7)\r\n$gameVariables.value(7)";
  check(command.hasReference(7, SearchType::Variable) && command.setReference(7, 123, SearchType::Variable) && command.script == "// $gameVariables.value(7)\r\n$gameVariables.value(123)",
        "Resume after a line comment inside a script field");

  command.script = "$gameSwitches . setValue ( 17 /* target */, !$gameSwitches.value\t(17) )";
  check(command.hasReference(17, SearchType::Switch) && command.setReference(17, 2, SearchType::Switch) && command.script == "$gameSwitches . setValue ( 2 /* target */, !$gameSwitches.value\t(2) )",
        "Preserve spacing and comments around direct switch arguments");

  command.script = "other. /* member */ $gameVariables.value(7); $gameVariables.value(7 /* offset */ + 1); '$gameVariables.value(7)'";
  const auto original = command.script;
  check(!command.hasReference(7, SearchType::Variable) && !command.setReference(7, 12, SearchType::Variable) && command.script == original, "Leave member access, expressions and strings untouched");
}

void continuationReferences() {
  ScriptCommand command;
  command.script = "/*";
  const auto ignored = std::make_shared<NextScriptCommand>();
  ignored->script = "$gameVariables.value(7);";
  const auto active = std::make_shared<NextScriptCommand>();
  active->script = "*/ $gameVariables.value(9)";
  command.moreScript = {ignored, active};
  check(!command.hasReference(7, SearchType::Variable), "Do not count a commented continuation");
  check(!command.setReference(7, 12, SearchType::Variable) && ignored->script == "$gameVariables.value(7);", "Do not edit a commented continuation");
  check(command.hasReference(9, SearchType::Variable), "Resume after a block comment closes");
  check(command.hasStringReference("value(7)", SearchType::Script), "Text search still includes comments");

  command.script = "$gameVariables.value(9); /*";
  active->script = "*/ $gameVariables.value(9); $gameVariables.value(9)";
  check(command.setReference(9, 123, SearchType::Variable) && command.script == "$gameVariables.value(123); /*" && active->script == "*/ $gameVariables.value(123); $gameVariables.value(123)" &&
            active->isModified() && !ignored->isModified(),
        "Replace only live references and mark their original rows");

  command.script = "$gameSwitches.setValue(";
  active->script = " 17, true)";
  command.moreScript = {nullptr, active};
  check(!command.hasRowReference(17, SearchType::Switch) && command.setReference(17, 2, SearchType::Switch) && active->script == " 2, true)", "Find the ID in a split call without changing its owner");
}

void locations() {
  const std::unordered_map<int, int> swap{{-1, 3}, {0, 4}, {1, 2}, {2, 1}, {3, -1}, {4, 0}, {5, 5}};
  SetEventLocationCommand move;
  move.mode = TransferMode::Exchange_With_Another_Event;
  move.event = move.y = 1;
  move.x = 2;
  check(move.hasReference(2, SearchType::Event) && !move.hasReference(1, SearchType::Map) && !move.isModified(), "Read-only event lookup");
  check(move.remapReferences(SearchType::Event, swap) && move.event == 2 && move.x == 1 && move.y == 1 && move.isModified(), "Simultaneous swap of both event IDs");
  move.mode = TransferMode::Direct;
  check(!move.hasReference(1, SearchType::Event) && !move.hasReference(1, SearchType::Variable), "Direct coordinates are literals");
  move.mode = TransferMode::Variable_Designation;
  check(move.setReference(1, 9, SearchType::Variable) && move.x == 9 && move.y == 9 && move.event == 2, "Indirect event coordinates");
  ShowAnimationCommand animation;
  animation.animation = 1;
  for (int id : {-1, 0, 3, 4, 5}) {
    animation.character = id;
    check(!animation.remapReferences(SearchType::Event, swap) && animation.character == id && !animation.isModified(), "Skip reserved IDs, invalid targets and no-op mappings");
    if (id < 1) {
      check(!animation.hasReference(id, SearchType::Event) && !animation.setReference(id, 1, SearchType::Event), "The player and this event are placeholders");
    }
  }
  animation.character = 1;
  check(!animation.setReference(1, -1, SearchType::Event) && !animation.remapReferences(SearchType::Animation, swap) && animation.setReference(1, 3, SearchType::Animation) &&
            animation.animation == 3 && animation.character == 1,
        "Animation and character ID are independent");
  auto destination = [&](auto& command) {
    command.mapId = command.x = command.y = 1;
    check(command.remapReferences(SearchType::Map, swap) && command.mapId == 2 && command.x == 1 && command.y == 1, "Direct map ID only");
    command.mode = TransferMode::Variable_Designation;
    command.mapId = 1;
    check(!command.hasReference(1, SearchType::Map) && !command.remapReferences(SearchType::Map, swap) && command.setReference(1, 8, SearchType::Variable) && command.mapId == 8 && command.x == 8 &&
              command.y == 8,
          "Indirect map and both coordinates are variables");
    command.mode = static_cast<TransferMode>(88);
    check(!command.setReference(8, 1, SearchType::Variable) && !command.hasReference(8, SearchType::Map), "Unknown transfer mode");
  };
  TransferPlayerCommand player;
  SetVehicleLocationCommand vehicle;
  destination(player);
  destination(vehicle);
  GetLocationInfoCommand location;
  location.variable = location.x = location.y = 1;
  location.source = LocationSource::Character;
  check(location.setReference(1, 8, SearchType::Event) && location.x == 8 && location.y == 1 && location.variable == 1, "Character location reads one event ID");
  location.source = LocationSource::Designation_with_variables;
  location.x = 1;
  check(!location.hasReference(1, SearchType::Event) && location.setReference(1, 9, SearchType::Variable) && location.variable == 9 && location.x == 9 && location.y == 9, "Location variable mode");
  ConditionalBranchCommand branch;
  branch.type = ConditionType::Variable;
  branch.variable.id = 1;
  branch.variable.source = VariableComparisonSource::Variable;
  branch.variable.otherId = 2;
  check(branch.setReference(2, 9, SearchType::Variable) && branch.variable.otherId == 9 && branch.variable.id == 1, "Replace the right comparison operand");
  branch.type = ConditionType::Enemy;
  branch.enemy.type = EnemyConditionType::State;
  branch.enemy.id = branch.enemy.stateId = 1;
  check(!branch.hasReference(1, SearchType::Enemy) && branch.setReference(1, 2, SearchType::State) && branch.enemy.id == 1 && branch.enemy.stateId == 2, "Enemy troop slot is independent of state");
  ControlVariables control;
  control.start = 1;
  control.end = 5;
  control.operand = VariableControlOperand::Script;
  control.script = "$gameVariables.value(6) + $gameMap.event(1).x";
  check(control.hasReference(4, SearchType::Range) && control.setReference(6, 7, SearchType::Variable) && !control.remapReferences(SearchType::Event, swap) &&
            control.script == "$gameVariables.value(7) + $gameMap.event(1).x",
        "Ranges, literal script variables and computed targets");
}

void characterLocations() {
  using Json = nlohmann::ordered_json;
  const auto query = [](const Json& operands) {
    return Json{{"code", 285}, {"indent", 0}, {"parameters", operands}};
  };
  const auto rows = Json::array({query({1, 0, 2, 3}), query({1, 0, 2, 3, nullptr}), query({1, 0, 2, 3, 99, "extra"})});
  TrackedVector<std::shared_ptr<IEventCommand>> commands;
  CommandRows::parseList(rows, commands);
  check(commands.size() == rows.size(), "Keep all character location rows");

  for (const auto& command : commands) {
    check(command && command->setReference(3, 7, SearchType::Event), "Remap character location without a Y coordinate");
  }

  auto expected = rows;
  for (auto& row : expected) {
    row.at("parameters").at(3) = 7;
  }

  auto result = Json::array();
  CommandParser::serialize(result, commands);
  check(result == expected, "Preserve optional and opaque character location operands");

  CommandRows::parseList(Json::array({query({1, 0, 0, 3}), query({1, 0, 1, 3, nullptr})}), commands);
  check(commands.size() == 2 && !commands.at(0) && !commands.at(1), "Coordinate and variable locations still require Y");
}

void locationRoundtrip() {
  using Json = nlohmann::ordered_json;
  Json source = Json::array();
  auto append = [&](int code, Json params) {
    source.push_back({{"code", code}, {"indent", 1}, {"parameters", params}});
  };
  append(201, {0, 1, 1, 2, 0, 0, "extension"});
  source.back()["custom"] = 1;
  append(202, {0, 0, 1, 1, 2});
  append(203, {1, 2, 2, 1, 0});
  append(212, {1, 1, true});
  append(213, {1, 1, false});
  append(285, {1, 0, 2, 1, 1});
  append(111, {6, 1, 2});
  append(122, {1, 1, 0, 3, 5, 1, 1});
  Json step = {{"code", 27}, {"indent", 1}, {"parameters", {1}}};
  append(205, {1, {{"list", Json::array({step})}, {"repeat", false}, {"skippable", true}, {"wait", false}}});
  append(505, Json::array({step}));
  append(111, {90, 1, "condition extension"});
  append(122, {1, 1, 0, 3, 7, 0, 0});
  append(9876, {1, 2, 3});
  source.back()["custom"] = {{"id", 1}};
  auto list = CommandParser{}.parse(source);
  const std::unordered_map<int, int> swap{{1, 2}, {2, 1}};
  int maps{}, events{}, switches{};
  for (auto& command : list) {
    maps += command->remapReferences(SearchType::Map, swap);
    events += command->remapReferences(SearchType::Event, swap);
    switches += command->setReference(1, 3, SearchType::Switch);
  }
  check(maps == 2 && events == 7 && switches == 1, "Count only commands with literal references");
  constexpr std::pair<int, int> operands[]{{0, 1}, {1, 2}, {2, 0}, {3, 0}, {4, 0}, {5, 3}, {6, 1}, {7, 5}, {8, 0}};
  for (const auto& [row, slot] : operands) {
    source[row]["parameters"][slot] = 2;
  }
  source[2]["parameters"][2] = 1;
  source[8]["parameters"][1]["list"][0]["parameters"][0] = 3;
  source[9]["parameters"][0]["parameters"][0] = 3;
  Json result = Json::array();
  CommandParser::serialize(result, list);
  check(source == result, "Preserve unknown commands, extension data, movement rows, coordinates and discriminators");
}

void roundtrip() {
  using Json = nlohmann::ordered_json;
  Json source = Json::array();
  auto append = [&](int code, Json params) {
    source.push_back({{"code", code}, {"indent", 1}, {"parameters", params}});
  };
  append(101, {"", 0, 0, 2, R"(Guard \V[7])", "keep"});
  append(401, {R"(Door \V[7], \\V[7], \n[7])"});
  append(302, {0, 7, 0, 0, false});
  append(605, {2, 7, 1, 300});
  append(605, {1, 7, 0, 0});
  append(355, {"const value = 7;"});
  append(655, {"$gameVariables.value(7);"});
  auto list = CommandParser{}.parse(source);
  if (list.size() != 3) {
    check(false, "Three grouped commands expected");
    return;
  }
  for (auto& command : list) {
    command->setReference(7, 81, SearchType::Variable);
    command->setReference(7, 33, SearchType::Armors);
  }
  source.front().at("parameters").at(4) = R"(Guard \V[81])";
  source[1]["parameters"][0] = R"(Door \V[81], \\V[7], \n[7])";
  source[3]["parameters"][1] = 33;
  source[6]["parameters"][0] = "$gameVariables.value(81);";
  Json result = Json::array();
  CommandParser::serialize(result, list);
  check(result == source, "Serialized child order, IDs, message escapes and indentation");
}

void variableDestinations(ReferenceSearch& refs, Event& event) {
  using Json = nlohmann::ordered_json;
  auto& list = event.pages().front().list();
  list.clear();
  const auto assign = std::make_shared<ControlVariables>();
  assign->setIndent(0);
  assign->start = 157;
  assign->end = 157;
  assign->constant = 509;
  const auto branch = std::make_shared<ConditionalBranchCommand>();
  branch->setIndent(0);
  branch->type = ConditionType::Variable;
  const auto copy = std::make_shared<ControlVariables>();
  copy->setIndent(1);
  copy->start = 159;
  copy->end = 159;
  copy->operand = VariableControlOperand::Variable;
  copy->variable = 12;
  const auto jump = std::make_shared<JumpToLabelCommand>(1, Json::array({"exit"}));
  const auto target = std::make_shared<LabelCommand>(0, Json::array({"exit"}));
  const auto transfer = std::make_shared<TransferPlayerCommand>();
  transfer->setIndent(0);
  transfer->mode = TransferMode::Variable_Designation;
  transfer->mapId = 157;
  transfer->x = 158;
  transfer->y = 159;
  list.push_back(assign);
  list.push_back(branch);
  list.push_back(copy);
  list.push_back(jump);
  list.push_back(std::make_shared<EndCommand>(0));
  list.push_back(target);
  list.push_back(transfer);
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 6, "Resolve a constant map across a conditional coordinate copy and shared exit");

  if (!refs.getCommands().empty()) {
    const auto hit = refs.getCommands().front();
    check(ReferenceSearch::matches(hit, 509, SearchType::Map), "Revalidate the destination using the same command flow");
    assign->constant = 508;
    check(!ReferenceSearch::matches(hit, 509, SearchType::Map), "Reject a stale transfer after the map constant changes");
    assign->constant = 509;
  }

  const auto lookup = std::make_shared<GetLocationInfoCommand>();
  lookup->setIndent(1);
  lookup->type = TileType::Event_ID;
  lookup->source = LocationSource::Direct_designation;
  lookup->variable = transfer->y;
  list.at(2) = lookup;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommands().front().getCommand() == transfer, "A conditional location lookup into a coordinate preserves the map at the shared exit");
  if (!refs.getCommands().empty()) {
    const auto hit = refs.getCommands().front();
    lookup->variable = transfer->mapId;
    check(!ReferenceSearch::matches(hit, 509, SearchType::Map), "A branch that replaces the map with an event ID invalidates the transfer result");
  }

  list.at(2) = copy;
  copy->start = 157;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "A conditional range write invalidates the map");
  copy->start = 159;
  list.push_back(jump->clone());
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "Reject an incoming jump from outside the assignment");
  refs.searchAllListsByTarget(157, SearchType::Variable);
  check(refs.getListSize() == 2, "Preserve references to both the assignment and transfer variable");
  list.clear();
  list.push_back(assign);
  const auto vehicle = std::make_shared<SetVehicleLocationCommand>();
  vehicle->setIndent(0);
  vehicle->mode = TransferMode::Variable_Designation;
  vehicle->mapId = 157;
  list.push_back(vehicle);
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommands().front().getCommand() == vehicle, "Resolve a vehicle destination from its map variable");

  const auto set = magic_enum::enum_integer(VariableControlOperation::_set__del_Set);
  const auto constant = magic_enum::enum_integer(VariableControlOperand::Constant);
  const auto code = magic_enum::enum_integer(EventCode::Control_Variables);
  TrackedVector<std::shared_ptr<IEventCommand>> parsed;
  CommandRows::parseList(Json::array({{{"code", code}, {"indent", 0}, {"parameters", {156.0, 158.0, set, constant, 509.0}}}}), parsed);
  const auto range = parsed.empty() ? nullptr : std::dynamic_pointer_cast<ControlVariables>(parsed.front());
  check(range != nullptr, "Parse the imported assignment before checking both transfer destinations");
  if (!range) {
    return;
  }

  list.at(0) = range;
  list.push_back(transfer);
  for (const int variable : {155, 156, 157, 158, 159}) {
    vehicle->mapId = variable;
    transfer->mapId = variable;
    refs.searchAllListsByTarget(509, SearchType::Map);
    if (variable < range->start || variable > range->end) {
      check(refs.getListSize() == 0, "Leave transfers outside a constant range unresolved");
    } else {
      check(refs.getListSize() == 2 && refs.getCommands().front().getCommand() == vehicle && refs.getCommands().back().getCommand() == transfer,
            "Resolve both vehicle and player destinations inside an inclusive constant range");
    }
  }

  range->end = std::numeric_limits<int>::max();
  vehicle->mapId = range->end;
  transfer->mapId = range->end;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 2, "Resolve the last slot of a wide assignment without expanding the range");
  range->end = 158;

  const auto source = std::make_shared<ControlVariables>(*assign);
  source->start = 156;
  source->end = 156;
  range->operand = VariableControlOperand::Variable;
  range->variable = source->start;
  const auto overwrite = std::make_shared<ControlVariables>(*source);
  overwrite->constant = 508;
  vehicle->mapId = 157;
  transfer->mapId = 158;
  list.clear();
  list.push_back(source);
  list.push_back(range);
  list.push_back(overwrite);
  list.push_back(vehicle);
  list.push_back(transfer);
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 2, "Read the source before writing an overlapping range and keep both copied destinations after the source changes");
  if (!refs.getCommands().empty()) {
    const auto hit = refs.getCommands().back();
    check(ReferenceSearch::matches(hit, 509, SearchType::Map), "Revalidate a copied transfer destination");
    source->constant = 508;
    check(!ReferenceSearch::matches(hit, 509, SearchType::Map), "Reject the stale copy when the original assignment changes");
    source->constant = 509;
  }

  refs.searchAllListsByTarget(508, SearchType::Map);
  check(refs.getListSize() == 0, "Later writes to the source do not change an earlier copy");
  range->operation = VariableControlOperation::_pl__del_Add;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "Arithmetic using a known map ID is not a copy");

  vehicle->mapId = 157;
  transfer->mapId = 157;
  list.clear();
  list.push_back(assign);
  list.push_back(std::make_shared<ScriptCommand>());
  list.push_back(vehicle);
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "Do not infer a map from a script");

  assign->setIndent(1);
  transfer->setIndent(1);
  list.clear();
  list.push_back(branch);
  list.push_back(assign);
  list.push_back(copy);
  list.push_back(transfer);
  list.push_back(std::make_shared<EndCommand>(0));
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 3, "Resolve a map assigned inside the same branch");

  copy->operand = VariableControlOperand::Script;
  for (const auto* read : {"$gamePlayer._x", "$gamePlayer._y + 58", " $gamePlayer.x-7 ", "$gamePlayer.y", "(5 - $gamePlayer._y)", "$gamePlayer._y + 43\r\n"}) {
    copy->script = read;
    refs.searchAllListsByTarget(509, SearchType::Map);
    check(refs.getListSize() == 1, "A player position read preserves the map assignment");
  }

  for (const auto* expression : {
           "$gamePlayer._x++",
           "$gamePlayer._y = 2",
           "$gamePlayer.x()",
           "$gamePlayer._x + 2; update()",
           "$gamePlayer._y +",
           "$gamePlayer._x - change()",
           "($gamePlayer._x + 2",
           "$gamePlayer.x\nupdate()",
           "5 - $gamePlayer.x++",
       }) {
    copy->script = expression;
    refs.searchAllListsByTarget(509, SearchType::Map);
    check(refs.getListSize() == 0, "Do not assume arbitrary script operands preserve the map assignment");
  }

  copy->script = "$gamePlayer._x";
  copy->start = 157;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "A position written to the map slot replaces its constant");

  list.at(2) = std::make_shared<ElseCommand>(0);
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "Do not carry a map assignment into Else");
  list.at(2) = std::make_shared<EndCommand>(0);
  list.at(3) = vehicle;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "Do not carry a map assignment past the branch");

  list.clear();
  assign->setIndent(0);
  const auto switches = std::make_shared<ControlSwitches>();
  switches->setIndent(0);
  switches->start = 157;
  switches->end = 157;
  branch->type = ConditionType::Switch;
  list.push_back(assign);
  list.push_back(switches);
  list.push_back(branch);
  list.push_back(transfer);
  list.push_back(std::make_shared<ElseCommand>(0));
  list.push_back(transfer->clone());
  list.push_back(std::make_shared<EndCommand>(0));
  list.push_back(vehicle);
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 2 && refs.getCommands().front().getStep() == 3 && refs.getCommands().back().getStep() == 5,
        "Switch writes and mutually exclusive transfers preserve the map in each arm");

  list.at(3) = copy;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 5, "The skipped write does not affect Else but still prevents inference after End");
  branch->type = ConditionType::Script;
  branch->script = "$gamePlayer._x >= 15";
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 5, "Recognize a player coordinate comparison");
  branch->script = "$gamePlayer._x >= 15 && update()";
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 0, "A script call in a condition can change the destination");

  list.clear();
  list.push_back(assign);
  list.push_back(vehicle);
  transfer->setIndent(0);
  const auto ship = std::make_shared<SetVehicleLocationCommand>(*vehicle);
  ship->vehicle = VehicleType::Ship;
  list.push_back(ship);
  list.push_back(transfer);
  list.push_back(vehicle->clone());
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 3 && refs.getCommands().back().getCommand() == transfer, "Vehicle placement preserves the destination until the player transfer waits");

  ship->mode = TransferMode::Direct;
  ship->mapId = 508;
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 2 && refs.getCommands().back().getCommand() == transfer, "A direct vehicle placement leaves a separate map variable intact");

  const auto checkTransfer = [&](const auto& effect) {
    list.clear();
    list.push_back(assign);
    list.push_back(effect);
    list.push_back(transfer);
    refs.searchAllListsByTarget(509, SearchType::Map);
    check(refs.getListSize() == 1 && refs.getCommands().front().getCommand() == transfer, "An immediate effect preserves the transfer destination");
    effect->waitForCompletion = true;
    refs.searchAllListsByTarget(509, SearchType::Map);
    check(refs.getListSize() == 0, "A waiting effect interrupts the destination assignment");
  };

  checkTransfer(std::make_shared<MovePictureCommand>(0, Json::array({1, nullptr, 0, 0, 16, 32, 100, 100, 255, 0, 60, false})));
  checkTransfer(std::make_shared<TintPictureCommand>(0, Json::array({1, {10, 20, 30, 40}, 60, false})));
  checkTransfer(std::make_shared<TintScreenCommand>(0, Json::array({{10, 20, 30, 40}, 60, false})));
  checkTransfer(std::make_shared<FlashScreenCommand>(0, Json::array({{10, 20, 30, 40}, 60, false})));
  checkTransfer(std::make_shared<ShakeScreenCommand>(0, Json::array({2, 3, 60, false})));
  checkTransfer(std::make_shared<SetWeatherEffectCommand>(0, Json::array({"rain", 2, 60, false})));
  checkTransfer(std::make_shared<ShowAnimationCommand>(0, Json::array({-1, 1, false})));
  checkTransfer(std::make_shared<ShowBalloonIconCommand>(0, Json::array({-1, 1, false})));

  list.clear();
  branch->type = ConditionType::Switch;
  assign->setIndent(1);
  const auto alternate = std::make_shared<ControlVariables>(*assign);
  alternate->constant = 508;
  list.push_back(branch);
  list.push_back(assign);
  list.push_back(std::make_shared<EventDummy>(1));
  list.push_back(std::make_shared<ElseCommand>(0));
  list.push_back(alternate);
  list.push_back(std::make_shared<EventDummy>(1));
  list.push_back(std::make_shared<EndCommand>(0));
  list.push_back(transfer);

  for (const int destination : {508, 509}) {
    refs.searchAllListsByTarget(destination, SearchType::Map);
    check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 7, "Find a shared transfer for either branch destination");
    if (!refs.getCommands().empty()) {
      const auto hit = refs.getCommands().front();
      check(ReferenceSearch::matches(hit, destination, SearchType::Map), "Revalidate each possible destination");
      for (const auto step : {2, 5}) {
        list.at(step) = std::make_shared<WaitCommand>(1, Json::array({1}));
        check(!ReferenceSearch::matches(hit, destination, SearchType::Map), "A wait in either path prevents a known destination after End");
        list.at(step) = std::make_shared<EventDummy>(1);
      }
    }
  }

  alternate->constant = assign->constant;
  refs.searchAllListsByTarget(508, SearchType::Map);
  check(refs.getListSize() == 0, "Discard a destination removed from the alternate path");
  refs.searchAllListsByTarget(509, SearchType::Map);
  check(refs.getListSize() == 1, "Count a shared transfer once when both branches set the same map");

  const auto initial = std::make_shared<ControlVariables>(*assign);
  initial->setIndent(0);
  initial->constant = 509;
  alternate->constant = 508;
  for (const bool overrideOnTrue : {true, false}) {
    list.clear();
    list.push_back(initial);
    list.push_back(branch);
    if (!overrideOnTrue) {
      list.push_back(std::make_shared<EventDummy>(1));
      list.push_back(std::make_shared<ElseCommand>(0));
    }

    list.push_back(alternate);
    list.push_back(std::make_shared<EventDummy>(1));
    list.push_back(std::make_shared<EndCommand>(0));
    list.push_back(transfer);
    const int last = static_cast<int>(list.size()) - 1;
    for (const int destination : {508, 509}) {
      refs.searchAllListsByTarget(destination, SearchType::Map);
      check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == last, "Find the default and override destinations of a single shared transfer");
      if (!refs.getCommands().empty()) {
        const auto hit = refs.getCommands().front();
        check(ReferenceSearch::matches(hit, destination, SearchType::Map), "Revalidate the conditional destination");
        list.at(list.size() - 3) = std::make_shared<WaitCommand>(1, Json::array({1}));
        check(!ReferenceSearch::matches(hit, destination, SearchType::Map), "Do not keep a shared destination across a wait in the override");
        list.at(list.size() - 3) = std::make_shared<EventDummy>(1);
      }
    }

    initial->constant = 508;
    refs.searchAllListsByTarget(509, SearchType::Map);
    check(refs.getListSize() == 0, "Drop a replaced default destination");
    initial->constant = 509;
  }
}

void comparisons(ReferenceSearch& refs, Event& event, CommonEvent& common) {
  using Json = nlohmann::ordered_json;
  auto& list = event.pages().front().list();
  list.clear();
  auto& commands = common.commands();
  commands.clear();
  const auto location = std::make_shared<GetLocationInfoCommand>(0, Json::array({4, 1, 0, 2, 1}));
  const auto map = std::make_shared<ControlVariables>(0, Json::array({4, 4, 0, 3, 7, 0, 0}));
  const auto equal = std::make_shared<ConditionalBranchCommand>(0, Json::array({1, 4, 0, 7, 0}));
  const auto unequal = std::make_shared<ConditionalBranchCommand>(0, Json::array({1, 4, 0, 7, 5}));
  list.push_back(location);
  list.push_back(equal);
  list.push_back(map);
  list.push_back(unequal);
  commands.push_back(map->clone());
  commands.push_back(equal->clone());
  refs.findAllReferences(7, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommonSize() == 1 && refs.getCommands().at(0).getStep() == 3 && refs.getCommons().at(0).getStep() == 1, "Map ID comparisons in pages and common events");
  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 1 && refs.getCommands().front().getCommand() == equal, "Event ID comparison points at the conditional branch");
  const auto& branch = refs.getCommands().front();
  check(ReferenceSearch::matches(branch, 7, SearchType::Event), "Validate the adjacent event ID assignment");
  list.at(0) = nullptr;
  check(!ReferenceSearch::matches(branch, 7, SearchType::Event), "Reject an event comparison after its assignment disappears");
  list.push_back(location);
  list.push_back(nullptr);
  list.push_back(equal);
  list.push_back(location);
  list.push_back(std::make_shared<ConditionalBranchCommand>(1, Json::array({1, 4, 0, 7, 0})));
  list.push_back(location);
  list.push_back(std::make_shared<ConditionalBranchCommand>(0, Json::array({1, 5, 0, 7, 0})));
  list.push_back(location);
  list.push_back(std::make_shared<ConditionalBranchCommand>(0, Json::array({1, 4, 1, 7, 0})));
  list.push_back(location);
  list.push_back(std::make_shared<ConditionalBranchCommand>(0, Json::array({1, 4, 0, 7, 1})));
  list.push_back(std::make_shared<GetLocationInfoCommand>(0, Json::array({4, 6, 0, 2, 1})));
  list.push_back(equal);
  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 0, "Do not infer targets across holes, indents, other variables, ranges or region queries");
  const auto note = std::make_shared<CommentCommand>(0, Json::array({"The event at the gate"}));
  note->nextComments.push_back(std::make_shared<NextCommentCommand>(0, Json::array({"Compare its ID"})));
  list.clear();
  list.push_back(location);
  list.push_back(note);
  list.push_back(equal);
  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 3 && ReferenceSearch::matches(refs.getCommands().front(), 7, SearchType::Event),
        "Follow the event ID past a multiline comment");
  list.at(0) = map;
  refs.searchAllListsByTarget(7, SearchType::Map);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 3, "Follow a map ID past a multiline comment");
  list.at(0) = location;
  note->setIndent(1);
  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 0, "Do not cross a scope change in a comment");
  const auto flash = std::make_shared<FlashScreenCommand>(0, Json::array({{10, 20, 30, 40}, 60, false}));
  list.at(1) = flash;
  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 2, "Keep an event ID across a nonwaiting flash");
  flash->waitForCompletion = true;
  if (!refs.getCommands().empty()) {
    check(!ReferenceSearch::matches(refs.getCommands().front(), 7, SearchType::Event), "Recheck the wait flag before navigating");
  }

  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 0, "A waiting flash interrupts the event ID query");
  const auto write = std::make_shared<ControlVariables>();
  write->setIndent(0);
  write->start = 5;
  write->end = std::numeric_limits<int>::max();
  list.clear();
  list.push_back(location);
  list.push_back(write);
  list.push_back(equal);
  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 1, "Keep an event ID across an independent write");
  if (!refs.getCommands().empty()) {
    const auto& hit = refs.getCommands().front();
    check(hit.getStep() == 2 && ReferenceSearch::matches(hit, 7, SearchType::Event), "Revalidate the branch at its original step");
    write->start = location->variable;
    check(!ReferenceSearch::matches(hit, 7, SearchType::Event), "An overlapping write invalidates the ID");
    write->start = 5;
    write->operand = VariableControlOperand::Script;
    check(!ReferenceSearch::matches(hit, 7, SearchType::Event), "Scripts may change other variables");
    write->operand = VariableControlOperand::Constant;
  }

  const auto tile = std::make_shared<GetLocationInfoCommand>(0, Json::array({5, magic_enum::enum_integer(TileType::Terrain_Tag), magic_enum::enum_integer(LocationSource::Direct_designation), 2, 1}));
  list.at(0) = map;
  list.at(1) = tile;
  refs.searchAllListsByTarget(7, SearchType::Map);
  check(refs.getListSize() == 1, "Keep a map ID across a tile read into a different variable");
  tile->variable = map->start;
  refs.searchAllListsByTarget(7, SearchType::Map);
  check(refs.getListSize() == 0, "A tile read replaces the previous map ID");

  const auto copy = std::make_shared<ControlVariables>();
  copy->setIndent(0);
  copy->start = location->variable;
  copy->end = 6;
  copy->operand = VariableControlOperand::Variable;
  copy->variable = location->variable;
  const auto reset = std::make_shared<ControlVariables>(*copy);
  reset->end = reset->start;
  reset->operand = VariableControlOperand::Constant;
  reset->constant = 22;
  const auto adjust = std::make_shared<ControlVariables>(*reset);
  adjust->start = 5;
  adjust->end = 5;
  adjust->operation = VariableControlOperation::_pl__del_Add;
  adjust->constant = 1;
  const auto copied = std::make_shared<ConditionalBranchCommand>(*equal);
  copied->variable.id = copy->end;
  list.clear();
  list.push_back(location);
  list.push_back(copy);
  list.push_back(reset);
  list.push_back(adjust);
  list.push_back(copied);
  refs.searchAllListsByTarget(7, SearchType::Event);
  check(refs.getListSize() == 1 && refs.getCommands().front().getStep() == 4, "Find a copied event ID after replacing the source and adjusting a sibling");
  if (!refs.getCommands().empty()) {
    const auto& hit = refs.getCommands().front();
    check(ReferenceSearch::matches(hit, 7, SearchType::Event), "Revalidate the copied event ID");
    copy->operation = VariableControlOperation::_pl__del_Add;
    check(!ReferenceSearch::matches(hit, 7, SearchType::Event), "Arithmetic is not an ID copy");
    copy->operation = VariableControlOperation::_set__del_Set;
  }

  for (const int changed : {reset->start, adjust->start}) {
    copied->variable.id = changed;
    refs.searchAllListsByTarget(7, SearchType::Event);
    check(refs.getListSize() == 0, "Reject a changed copy");
  }

  list.at(0) = map;
  copied->variable.id = copy->end;
  refs.searchAllListsByTarget(7, SearchType::Map);
  check(refs.getListSize() == 1, "Find a copied map ID");

  list.clear();
  list.push_back(map);
  list.push_back(unequal);
  map->end = 5;
  refs.searchAllListsByTarget(7, SearchType::Map);
  check(refs.getListSize() == 0, "Do not infer a map from a variable range");
  map->end = 4;
  map->operation = VariableControlOperation::_pl__del_Add;
  refs.searchAllListsByTarget(7, SearchType::Map);
  check(refs.getListSize() == 0, "Arithmetic does not assign a map ID");
}

void eventNames(const Database& db) {
  using Json = nlohmann::ordered_json;
  const Json events = Json::array({nullptr, {{"name", "Harbor"}}, nullptr, {{"name", ""}}});
  const Json draft = {{"id", 1}, {"name", "Pier"}};
  const auto original = db.eventNameOrId(1);
  {
    const Database::EventNameScope map(db, &events, nullptr);
    check(db.eventNameOrId(-1) == "Player" && db.eventNameOrId(0) == "This Event", "Special character targets keep their labels");
    check(db.eventNameOrId(1) == "Harbor" && db.eventNameOrId(3) == "#003", "Use the working map and pad unnamed event slots");
    check(db.eventNameOrId(2) == "?" && db.eventNameOrId(4) == "?", "Skip deleted and missing events");
    {
      const Database::EventNameScope editing(db, &events, &draft);
      check(db.eventNameOrId(1) == "Pier" && db.eventNameOrId(3) == "#003", "Only override the event being edited");
    }

    check(db.eventNameOrId(1) == "Harbor", "Restore the map after formatting a draft");
  }

  check(db.eventNameOrId(1) == original, "Restore the database after formatting a map");
}

void routePreview(const Database& db) {
  using Json = nlohmann::ordered_json;
  using magic_enum::enum_integer;
  const Json step{{"code", enum_integer(EventCode::Move_Right)}, {"indent", nullptr}};
  const Json stop{{"code", enum_integer(EventCode::Event_Dummy)}, {"parameters", Json::array()}};
  const Json route{{"list", Json::array({step, stop})}, {"repeat", false}, {"skippable", false}, {"wait", true}};
  const Json parent{{"code", enum_integer(EventCode::Set_Movement_Route)}, {"indent", 0}, {"parameters", {0, route}}};
  const Json blank{{"code", enum_integer(EventCode::Movement_Route_Step)}, {"indent", nullptr}, {"parameters", Json::array()}, {"note", "keep"}};
  auto valid = blank;
  valid.at("parameters") = Json::array({step, "extra"});
  const auto input = Json::array({parent, blank, valid});
  const auto rows = CommandParser{}.parse(input);
  auto saved = Json::array();
  CommandParser::serialize(saved, rows);
  check(saved == input, "Keep empty route rows distinct from stop steps and retain plugin operands");

  TrackedVector<std::shared_ptr<IEventCommand>> parsed;
  CommandRows::parseList(input, parsed);
  Json restored = Json::array();
  CommandParser::serialize(restored, parsed);
  check(restored == input, "Preserve an empty display row through reference search");

  CommandRows isolated;
  isolated.parse(Json::array({blank}));
  check(isolated.command(0) == nullptr, "Reject an empty movement row without its route");
  auto malformed = blank;
  malformed.at("parameters") = Json::array({"broken"});
  isolated.parse(Json::array({parent, malformed}));
  check(isolated.command(0) == nullptr, "Reject malformed steps even when attached to a route");

  const auto copy = std::dynamic_pointer_cast<SetMovementRouteCommand>(rows.front()->clone());
  if (!copy || copy->editNodes.size() != 2) {
    check(false, "Clone both movement display rows");
    return;
  }

  const auto plain = copy->stringRep(db, false);
  copy->editNodes.insert(copy->editNodes.begin(), nullptr);
  check(copy->stringRep(db, false) == plain && plain.ends_with(DecodeEnumName(EventCode::Move_Right)), "Skip absent rows without hiding later route steps");
  const MovementRouteStepCommand empty(std::nullopt);
  Json record;
  empty.serialize(record);
  check(record.at("indent").is_null() && record.at("parameters") == Json::array() && empty.stringRep(db).empty(), "Allow an unfinished movement row without a block indent");
}

void balloonPreview(const Database& db) {
  ShowBalloonIconCommand balloon;
  for (const auto icon : magic_enum::enum_values<BalloonIcon>()) {
    balloon.index = icon;
    for (const int target : {-1, 0, 1}) {
      balloon.id = target;
      for (const bool wait : {false, true}) {
        balloon.waitForCompletion = wait;
        const auto plain = balloon.stringRep(db, false);
        const auto label = db.eventNameOrId(target) + ", " + DecodeEnumName(icon);
        check(plain.ends_with(wait ? label + " " + Database::parentheses("Wait") : label), "Separate the balloon target, icon and optional wait marker");

        std::string text;
        for (const auto& run : ColorFormatter::runs(balloon.stringRep(db, true))) {
          text += run.text;
        }

        check(text == plain, "Balloon colors preserve the preview text");
      }
    }
  }
}

void locationPreview(const Database& db) {
  for (const auto mode : magic_enum::enum_values<TransferMode>()) {
    for (const auto direction : magic_enum::enum_values<Direction>()) {
      const nlohmann::ordered_json params = {1, magic_enum::enum_integer(mode), 2, 3, magic_enum::enum_integer(direction)};
      SetEventLocationCommand move(std::nullopt, params);
      check(move.remapReferences(SearchType::Event, {{1, 2}, {2, 1}}), "Remap the event before previewing its location");
      const auto plain = move.stringRep(db, false);
      if (direction == Direction::Retain) {
        check(!plain.contains("Direction"), "Retain omits the direction label");
      } else {
        check(plain.ends_with("(Direction: " + DecodeEnumName(direction) + ")"), "Preview the direction stored in the command");
      }

      std::string text;
      for (const auto& run : ColorFormatter::runs(move.stringRep(db, true))) {
        text += run.text;
      }

      check(text == plain, "Plain location previews contain no color markup");
      auto expected = params;
      expected.at(0) = 2;
      if (mode == TransferMode::Exchange_With_Another_Event) {
        expected.at(2) = 1;
      }

      auto saved = nlohmann::ordered_json::array();
      move.serializeParameters(saved);
      check(saved == expected, "Remapping preserves the direction and coordinate operands");
    }
  }
}

void troopReferences() {
  const auto database = std::make_shared<Database>("", "", "");
  auto& troop = database->troops.emplace().troops().emplace_back();
  troop.setValid(true);
  troop.setId(9);
  troop.members().emplace_back().setEnemyId(7);
  troop.members().emplace_back().setEnemyId(7);
  troop.pages().resize(2);
  auto& page = troop.pages().back();
  auto& condition = page.conditions();
  condition.setEnemyValid(true);
  condition.setEnemyIndex(7);
  condition.setActorId(7);
  condition.setSwitchId(7);
  condition.setSwitchValid(true);
  const auto message = std::make_shared<ShowTextCommand>();
  message->text.emplace_back(std::make_shared<NextTextCommand>())->text = "Raise guard";
  page.list().push_back(message);
  const auto script = std::make_shared<ScriptCommand>();
  script->script = "$gameVariables.value(7)";
  page.list().push_back(script);

  ReferenceSearch search;
  const auto& rows = search.getTroops();
  search.findAllReferences(7, SearchType::Enemy);
  check(search.totalSize() == 2 && rows.size() == 2 && rows.front().getDataId() == 0 && rows.back().getDataId() == 1, "Troop member slots are independent of enemy conditions");
  if (rows.size() == 2) {
    troop.members().pop_back();
    check(ReferenceSearch::matches(rows.front(), 7, SearchType::Enemy) && !ReferenceSearch::matches(rows.back(), 7, SearchType::Enemy), "Reject deleted troop member");
  }

  search.findAllReferences(7, SearchType::Actor);
  check(rows.empty(), "Ignore inactive actor condition");
  condition.setActorValid(true);
  search.findAllReferences(7, SearchType::Actor);
  check(rows.size() == 1 && rows.front().getParentId() == 9 && rows.front().getPage() == 1 && rows.front().getStep() < 0, "Resolve actor condition on second battle page");
  search.findAllReferences(7, SearchType::Switch);
  check(rows.size() == 1 && ReferenceSearch::matches(rows.front(), 7, SearchType::Switch), "Resolve enabled troop switch");
  condition.setSwitchValid(false);
  check(rows.size() == 1 && !ReferenceSearch::matches(rows.front(), 7, SearchType::Switch), "Reject disabled troop switch");

  search.findAllReferences("guard", SearchType::Text);
  check(rows.size() == 1 && rows.front().getStep() == 1 && ReferenceSearch::matches(rows.front(), "guard", SearchType::Text), "Resolve attached battle text line");
  search.findAllReferences(7, SearchType::Variable);
  check(rows.size() == 1 && rows.front().getStep() == 2 && rows.front().getCommand() == script && ReferenceSearch::matches(rows.front(), 7, SearchType::Variable), "Battle command after continuation");
  script->script = "/*";
  const auto ignored = std::make_shared<NextScriptCommand>();
  ignored->script = "$gameVariables.value(7)";
  const auto active = std::make_shared<NextScriptCommand>();
  active->script = "*/ $gameVariables.value(7)";
  script->moreScript = {ignored, active};
  search.findAllReferences(7, SearchType::Variable);
  check(rows.size() == 1 && rows.front().getCommand() == active && rows.front().getStep() == 4 && ReferenceSearch::matches(rows.front(), 7, SearchType::Variable),
        "Navigate to the live continuation after a block comment");
  script->script = "`";
  check(rows.size() == 1 && !ReferenceSearch::matches(rows.front(), 7, SearchType::Variable), "Recheck the parent when a continuation becomes quoted");
  script->script = "/*";
  troop.pages().pop_back();
  check(rows.size() == 1 && !ReferenceSearch::matches(rows.front(), 7, SearchType::Variable), "Reject removed battle page");
  search.clear();
  check(rows.empty() && search.totalSize() == 0, "Clear battle references");

  const auto staged = std::make_shared<ReferenceSearchData>();
  staged->owner = database;
  staged->troops = std::make_shared<Troops>();
  auto& draft = staged->troops->troops().emplace_back();
  draft.setId(9);
  draft.setValid(true);
  draft.members().emplace_back().setEnemyId(3);
  ReferenceSearch pending(staged);
  pending.findAllReferences(7, SearchType::Enemy);
  check(pending.getTroops().empty(), "Draft troops replace loaded records");
  pending.findAllReferences(3, SearchType::Enemy);
  check(pending.getTroops().size() == 1 && ReferenceSearch::matches(pending.getTroops().front().forNavigation(), 3, SearchType::Enemy), "Navigate within the staged troop snapshot");
}

void search(ReferenceSearch& refs) {
  Database db("", "", "");
  locationPreview(db);
  routePreview(db);
  balloonPreview(db);
  ShowBattleAnimationCommand battle;
  battle.enemy = 4;
  check(battle.stringRep(db, false).ends_with("#5, " + db.animationNameOrId(battle.animation)), "Battle targets use one-based numbers in previews");
  battle.targetAllEnemies = true;
  const auto all = battle.stringRep(db, false);
  check(all.ends_with("Entire Troop, " + db.animationNameOrId(battle.animation)), "The all-enemies flag overrides the enemy index");
  battle.enemy = -1;
  battle.targetAllEnemies = false;
  check(battle.stringRep(db, false) == all, "A negative enemy index also targets the whole troop");

  eventNames(db);
  refs.findAllReferences(7, SearchType::State);
  check(refs.totalSize() == 0, "Empty database");
  db.gameConstants.emplace().switches.emplace(7, "Door");
  MovementScriptCommand script;
  script.script = "$gameSwitches.value(SW_Door)";
  check(script.hasReference(7, SearchType::Switch) && !script.hasReference(8, SearchType::Switch) && db.gameConstants->switches.size() == 1, "Game constants are read-only");
  check(script.setReference(7, 17, SearchType::Switch) && script.script == "$gameSwitches.value(17)", "Script alias remap");
  auto& maps = db.mapInfos.emplace().mapInfos();
  maps.resize(837);
  for (int i = 1; i <= 836; ++i) {
    maps[i].emplace().setId(i);
  }
  auto& info = *maps[3];
  info.createMap(20, 10);
  info.map()->setTilesetId(7);
  info.map()->encounterList().emplace_back().setTroopId(7);
  info.map()->encounterList().emplace_back().setTroopId(7);
  refs.findAllReferences(7, SearchType::Troop);
  check(refs.getMaps().size() == 2 && refs.totalSize() == 2 && refs.getMaps().back().getStep() == 1, "Keep duplicate encounter rows");
  info.map()->encounterList().at(1).setTroopId(8);
  check(!ReferenceSearch::matches(refs.getMaps().back(), 7, SearchType::Troop), "Reject a changed encounter");
  refs.findAllReferences(7, SearchType::Tileset);
  check(refs.totalSize() == 1 && refs.getMaps().front().getMapId() == 3 && refs.getMaps().front().getStep() < 0, "Map tileset");
  refs.findAllReferences("Fortress", SearchType::EventName);
  check(refs.getMaps().empty(), "Clear map matches for text searches");

  auto& event = *info.map()->createNewEvent();
  event.setName("Fortress");
  event.setX(4);
  event.setY(2);
  auto& page = event.pages().front();
  auto& c = page.conditions();
  c.setSwitch1Id(7);
  c.setSwitch2Id(7);
  c.setSwitch1Valid(true);
  c.setSwitch2Valid(false);
  auto sw = std::make_shared<ControlSwitches>();
  sw->start = sw->end = 7;
  page.list().clear();
  page.list().push_back(nullptr);
  page.list().push_back(sw);
  auto& commons = db.commonEvents.emplace().events();
  commons.resize(3);
  for (int i = 1; i <= 2; ++i) {
    auto& e = commons[i].emplace();
    e.setId(i);
    e.setSwitchId(7);
    e.setTrigger(i == 1 ? CommonEventTriggerType::None : CommonEventTriggerType::Parallel);
    e.commands().clear();
    if (i == 1) {
      e.commands().push_back(nullptr);
    }
    e.commands().push_back(sw->clone());
  }
  auto queued = FileQueue::instance().totalTasks();
  refs.findAllReferences(7, SearchType::Switch);
  check(FileQueue::instance().totalTasks() == queued && !maps[836]->mapLoaded(), "No lazy loading");
  check(refs.getEventSize() == 1 && refs.getEvents()[0].getPage() == 0 && refs.getEvents()[0].getEvent() == &event && refs.getEvents()[0].getTile() == 44, "Page zero and map tile");
  check(refs.getListSize() == 1 && refs.getCommands()[0].getStep() == 1, "Preserve sparse step");
  check(refs.getCommonSize() == 3 && refs.getCommons()[0].getStep() == 1 && refs.getCommons()[1].getStep() == -2 && refs.getCommons()[2].getStep() == 0, "Reset step for each common event");
  auto& parallel = commons.at(2);
  if (!parallel || refs.getCommons().size() != 3) {
    check(false, "Expected the parallel event and its trigger");
    return;
  }

  const auto& trigger = refs.getCommons().at(1);
  check(trigger.isTrigger() && ReferenceSearch::matches(trigger, 7, SearchType::Switch), "Resolve a common event trigger");
  parallel->setTrigger(CommonEventTriggerType::None);
  check(!ReferenceSearch::matches(trigger, 7, SearchType::Switch), "Reject a disabled common event trigger");
  parallel->setTrigger(CommonEventTriggerType::Parallel);
  check(!commons[1]->setReference(7, 8, SearchType::Switch) && !commons[2]->setReference(7, 8, SearchType::Variable), "Ignore inactive or wrong trigger");
  event.setEventReference(-1, 7, 8, SearchType::Switch);
  event.setEventReference(0, 7, 8, SearchType::Switch);
  check(c.switch1Id() == 8 && c.switch2Id() == 7 && event.isConditionalReference(7, SearchType::Switch).empty(), "Ignore disabled condition");
  check(!ReferenceSearch::matches(refs.getEvents().front(), 7, SearchType::Switch), "Reject a changed page condition");
  c.setSwitch2Valid(true);
  c.setSwitch2Id(8);
  check(event.isConditionalReference(8, SearchType::Switch).size() == 1, "One match per page");
  event.setEventReference(0, 8, 7, SearchType::Switch);
  check(c.switch1Id() == 7 && c.switch2Id() == 7, "Both active references update");
  auto& items = db.items.emplace().items();
  items.resize(3);
  for (int i = 1; i <= 2; ++i) {
    items[i].setId(i);
    auto& effect = items[i].effects().emplace_back();
    effect.setCode(EffectCode::Add_State);
    effect.setDataId(7);
    effect.setValue1(0.25f);
  }
  auto& actor = db.actors.emplace().actorList().emplace_back();
  actor.setId(9);
  auto& trait = actor.traits().emplace_back();
  trait.setCode(TraitCode::State_Resist);
  trait.setDataId(7);
  refs.findAllReferences(7, SearchType::State);
  check(refs.totalSize() == 3 && refs.getEffects().size() == 2 && refs.getEffects()[1].getDataId() == 0 && refs.getEffects()[1].getParentId() == 2 && refs.getTraits().size() == 1 &&
            refs.getTraits()[0].getParentType() == SpecialDataParent::Actors,
        "Effect ID, per-parent slot, traits, total");
  const auto& effectHit = refs.getEffects().front();
  const auto& traitHit = refs.getTraits().front();
  check(effectHit.property(7, SearchType::State) && traitHit.property(7, SearchType::State), "Resolve typed effects and traits");
  check(!effectHit.property(7, SearchType::Skill) && !traitHit.property(7, SearchType::Skill), "Reject a different reference type");
  check(trait.setReference(7, 8, SearchType::State) && items[1].effects()[0].setReference(7, 8, SearchType::State) && items[1].effects()[0].value1() == 0.25f, "Update IDs without changing chance");
  check(!effectHit.property(7, SearchType::State) && !traitHit.property(7, SearchType::State), "Reject stale property targets");
  refs.findAllReferences("Fort", SearchType::EventName);
  check(refs.totalSize() == 1 && refs.getEventSize() == 1 && refs.getEvents()[0].getPage() == -1, "Clear stale results on name query");
  check(ReferenceSearch::matches(refs.getEvents().front(), "Fort", SearchType::EventName), "Resolve a name query");
  event.setName("Keep");
  check(!ReferenceSearch::matches(refs.getEvents().front(), "Fort", SearchType::EventName), "Reject a renamed event");
  event.setName("Fortress");
  auto transfer = std::make_shared<TransferPlayerCommand>();
  transfer->mapId = 7;
  page.list().push_back(transfer);
  commons[2]->commands().push_back(transfer->clone());
  refs.findAllReferences(7, SearchType::Map);
  check(refs.totalSize() == 2 && refs.getListSize() == 1 && refs.getCommonSize() == 1 && refs.getCommands()[0].getMapId() == 3 && refs.getCommons()[0].getCommonEventId() == 2 &&
            FileQueue::instance().totalTasks() == queued,
        "Global map references include map events and common events without lazy loading");
  auto message = std::make_shared<ShowTextCommand>();
  for (const auto* text : {"door", "open door", "closed door"}) {
    message->text.emplace_back(std::make_shared<NextTextCommand>())->text = text;
  }

  page.list().push_back(message);
  page.list().push_back(sw);
  refs.findAllReferences("door", SearchType::Text);
  const auto& hits = refs.getCommands();
  check(hits.size() == 3 && hits[0].getStep() == 4 && hits[1].getStep() == 5 && hits[2].getStep() == 6 && hits[1].getCommand() == message->text[1], "Each attached command has its own source step");
  const auto& line = hits.at(1);
  check(ReferenceSearch::matches(line, "open door", SearchType::Text), "Resolve the selected attached line");
  message->text.at(1)->text = "closed";
  check(!ReferenceSearch::matches(line, "door", SearchType::Text), "Matching siblings cannot validate an edited line");
  message->text.at(1)->text = "open door";
  check(message->hasStringReference("door", SearchType::Text), "Parent lookups still include attached rows");
  for (int id = 1; id <= 2; ++id) {
    auto& list = commons.at(id)->commands();
    list.clear();
    list.push_back(message->clone());
  }

  refs.searchAllCommonByText("door", SearchType::Text);
  const auto& commonHits = refs.getCommons();
  check(commonHits.size() == 6, "Search all attached lines in each common event");
  for (std::size_t index = 0; index < commonHits.size(); ++index) {
    const auto& hit = commonHits.at(index);
    check(hit.getCommonEventId() == static_cast<int>(index / 3) + 1 && hit.getStep() == static_cast<int>(index % 3) + 1, "Restart source steps in each common event");
  }

  auto& first = commons.at(1);
  if (!first || first->commands().empty() || commonHits.size() != 6) {
    check(false, "Expected both groups of attached common event lines");
    return;
  }

  const auto& commonLine = commonHits.at(1);
  check(ReferenceSearch::matches(commonLine, "door", SearchType::Text), "Resolve a common event continuation");
  auto& parent = first->commands().front();
  parent = parent->clone();
  check(!ReferenceSearch::matches(commonLine, "door", SearchType::Text), "Reject replacement commands with identical text");

  refs.findAllReferences(7, SearchType::Switch);
  check(refs.getListSize() == 2 && refs.getCommands()[1].getStep() == 7, "Continue counting after attached rows");
  if (auto& common = commons.at(2); common) {
    variableDestinations(refs, event);
    comparisons(refs, event, *common);
  }

  refs.findAllReferences(7, SearchType::Switch);
}

void reopenProject() {
  std::optional<Database> project;
  auto& original = project.emplace("first", "first/Game.rpgproject", "");
  original.commonEvents.emplace().events().emplace_back().emplace().setId(1);
  const auto command = std::make_shared<ControlSwitches>();
  const SearchResult hit(1, command, 0);
  check(hit.isCurrent() && hit.getCommonEvent() && hit.getCommand() == command, "Resolve a live search hit");

  auto& replacement = project.emplace("second", "second/Game.rpgproject", "");
  replacement.commonEvents.emplace().events().emplace_back().emplace().setId(1);
  const SearchResult fresh(1, 0);
  check(fresh.isCurrent() && fresh.getCommonEvent(), "Resolve the new project at the same address");
  check(!hit.isCurrent() && !hit.getCommonEvent() && !hit.getCommand(), "Reject matching IDs from a different project");
}
} // namespace

int main() {
  eventEntries();
  recordEntries();
  reindexProperties();
  loadedLearnings();
  reopenProject();
  commands();
  scriptReferences();
  continuationReferences();
  locations();
  characterLocations();
  locationRoundtrip();
  roundtrip();
  ReferenceSearch refs;
  refs.findAllReferences(7, SearchType::Switch);
  check(refs.totalSize() == 0, "Missing database");
  troopReferences();
  search(refs);
  check(!refs.getEvents().empty() && !refs.getEvents()[0].getEvent() && refs.getEvents()[0].getTile() == -1 && !refs.getCommons().empty() && !refs.getCommons()[0].getCommonEvent(),
        "Stale result after project close");
  return failures ? 1 : 0;
}
