#include "Database/CommandPairs.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommandSequence.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/Enums.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommandDraft.hpp"
#include "Database/EventCommands/ChangeActorImage.hpp"
#include "Database/EventCommands/ChangeArmors.hpp"
#include "Database/EventCommands/ChangeGold.hpp"
#include "Database/EventCommands/ChangeItems.hpp"
#include "Database/EventCommands/ChangeMapDisplayName.hpp"
#include "Database/EventCommands/ChangeMenuAccess.hpp"
#include "Database/EventCommands/ChangeTransparency.hpp"
#include "Database/EventCommands/ChangeVehicleImage.hpp"
#include "Database/EventCommands/ChangeWeapons.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/MovePicture.hpp"
#include "Database/EventCommands/SelectItem.hpp"
#include "Database/EventCommands/SetWeatherEffect.hpp"
#include "Database/EventCommands/ShakeScreen.hpp"
#include "Database/EventCommands/ShowPicture.hpp"
#include "Database/EventCommands/TintScreen.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Database/EventCommands/Wait.hpp"
#include "Database/EventPage.hpp"
#include "Database/Globals.hpp"
#include "Database/MapEvents.hpp"
#include "Database/PictureEasing.hpp"
#include "Database/TrackedVector.hpp"
#include "Utils/Translation.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <optional>

#include <cstdlib>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <string>
#include <string_view>
#include <utility>

namespace {
struct PageListener {
  std::string name;

  void changed([[maybe_unused]] EventPage* page, const std::string& value) {
    name = value;
  }
};

template <typename Command>
bool checkInventoryEdit() {
  using Json = nlohmann::ordered_json;
  Command expected;
  const auto record = [&] {
    auto args = Json::array();
    expected.serializeParameters(args);
    args.push_back(Json{{"rate", 2}});
    args.push_back("bonus");
    return Json::array({{{"code", magic_enum::enum_integer(expected.code())}, {"indent", 1}, {"parameters", args}}});
  };

  const auto input = record();
  const auto commands = CommandParser{}.parse(input);
  if (commands.size() != 1) {
    return false;
  }

  const auto command = std::dynamic_pointer_cast<Command>(commands.front());
  if (!command) {
    return false;
  }

  expected.operand = 17;
  command->operand = expected.operand;
  auto saved = Json::array();
  CommandParser::serialize(saved, commands);
  return saved == record();
}

bool checkImportedWeather() {
  using Json = nlohmann::ordered_json;
  constexpr auto code = magic_enum::enum_integer(EventCode::Set_Weather_Effect);
  for (const auto* name : {"AshFall", "Rain"}) {
    Json input = Json::array({{{"code", code}, {"indent", 0}, {"parameters", {name, 4, 60, true, "extra"}}}});
    TrackedVector<std::shared_ptr<IEventCommand>> commands;
    CommandRows::parseList(input, commands);
    if (commands.size() != 1) {
      return false;
    }

    const auto weather = std::dynamic_pointer_cast<SetWeatherEffectCommand>(commands.front());
    if (!weather || weather->customName != name) {
      return false;
    }

    weather->power = 7;
    input.front().at("parameters").at(1) = weather->power;
    auto saved = Json::array();
    CommandParser::serialize(saved, commands);
    if (saved != input) {
      return false;
    }
  }

  return !validCommandParameters(code, {"", 4, 60, true}) && !validCommandParameters(code, {1, 4, 60, true});
}

bool checkVariableOperands() {
  using Json = nlohmann::ordered_json;
  const auto parameters = [](const ControlVariables& command) {
    auto args = Json::array();
    command.serializeParameters(args);
    args.at(0) = 2.0;
    args.at(1) = 4.0;
    args.push_back({{"plugin", {"first", true, 7}}});
    args.push_back(nullptr);
    return args;
  };

  ControlVariables command;
  command.constant = -8;
  command.variable = 19;
  command.random = {.min = 5, .max = 12};
  command.gameData = {.type = GameDataType::Actor, .value = 1, .rawSource = magic_enum::enum_integer(ActorDataSource::Max_HP)};
  command.script = "Math.PI";
  rpgm::EventCommandDraft draft;
  for (const auto source : magic_enum::enum_values<VariableControlOperand>()) {
    command.operand = source;
    command.operation = VariableControlOperation::Set;
    const auto row = Json{{"code", magic_enum::enum_integer(command.code())}, {"parameters", parameters(command)}};
    for (const auto destination : magic_enum::enum_values<VariableControlOperand>()) {
      draft.open(row);
      command.operation = VariableControlOperation::Add;
      command.operand = destination;
      draft.setVariableOperand(command);
      if (draft.parameters().dump() != parameters(command).dump()) {
        return false;
      }
    }
  }

  command.operand = VariableControlOperand::Game_Data;
  command.gameData = {.type = GameDataType::Last, .value = magic_enum::enum_integer(LastDataSource::Last_Target_Actor_ID)};
  auto args = parameters(command);
  args.at(5) = static_cast<double>(command.gameData.value);
  draft.open({{"code", magic_enum::enum_integer(command.code())}, {"parameters", args}});
  draft.setVariableOperand(command);
  return draft.parameters().dump() == args.dump();
}

bool checkControlRanges() {
  using Json = nlohmann::ordered_json;
  const auto set = magic_enum::enum_integer(VariableControlOperation::Set);
  const auto constant = magic_enum::enum_integer(VariableControlOperand::Constant);
  for (const auto type : {EventCode::Control_Switches, EventCode::Control_Variables}) {
    const auto code = magic_enum::enum_integer(type);
    const bool switches = type == EventCode::Control_Switches;
    auto args = switches ? Json{156.0, 158.0, magic_enum::enum_integer(ValueControl::ON)} : Json{156.0, 158.0, set, constant, 509.0};
    args.push_back(Json{{"plugin", true}});
    rpgm::EventCommandDraft draft;
    draft.open({{"code", code}, {"indent", 0}, {"parameters", args}});
    if (!draft.hasValidParameters(509) || !draft.setControlRange(156, 159)) {
      return false;
    }

    args.at(1) = 159;
    if (switches) {
      draft.setSwitch(ValueControl::OFF);
      args.at(2) = magic_enum::enum_integer(ValueControl::OFF);
    }

    if (draft.parameters().dump() != args.dump() || draft.setControlRange(0, 159) || draft.parameters().dump() != args.dump()) {
      return false;
    }

    for (const auto& invalid : {Json(156.5), Json(std::numeric_limits<std::uint64_t>::max())}) {
      args.at(0) = invalid;
      if (validCommandParameters(code, args)) {
        return false;
      }
    }
  }

  return true;
}

bool checkCompactTransfers() {
  using Json = nlohmann::ordered_json;
  const auto code = magic_enum::enum_integer(EventCode::Transfer_Player);
  const auto direct = magic_enum::enum_integer(TransferMode::Direct);
  const auto retain = magic_enum::enum_integer(Direction::Retain);
  const auto up = magic_enum::enum_integer(Direction::Up);
  const auto white = magic_enum::enum_integer(Fade::White);
  if (TransferPlayerCommand{}.fade != Fade::Black || validCommandParameters(code, Json{direct, 7, 1}) || validCommandParameters(code, Json{direct, 7, 1, 2, 1.5}) ||
      validCommandParameters(code, Json{direct, 7, 1, 2, up, "bad"})) {
    return false;
  }

  for (const auto& args : {Json{direct, 7, 1, 2}, Json{direct, 7, 1, 2, up}}) {
    const auto rows = Json::array({{{"code", code}, {"indent", 0}, {"parameters", args}, {"plugin", true}}});
    TrackedVector<std::shared_ptr<IEventCommand>> commands;
    CommandRows::parseList(rows, commands);
    if (commands.size() != 1) {
      return false;
    }

    const auto player = std::dynamic_pointer_cast<TransferPlayerCommand>(commands.at(0));
    if (!player || player->fade != Fade::None) {
      return false;
    }

    auto saved = Json::array();
    CommandParser::serialize(saved, commands);
    if (saved != rows || !player->setReference(7, 9, SearchType::Map)) {
      return false;
    }

    player->fade = Fade::White;
    saved.clear();
    CommandParser::serialize(saved, commands);
    auto expected = rows;
    expected.front().at("parameters") = Json{direct, 9, 1, 2, args.size() == 4 ? retain : up, white};
    if (saved != expected) {
      return false;
    }
  }

  return true;
}

bool checkImportedLocations() {
  using Json = nlohmann::ordered_json;
  const auto check = [](EventCode type, const Json& args) {
    const int code = magic_enum::enum_integer(type);
    if (!validCommandParameters(code, args)) {
      return false;
    }

    const Json input = Json::array({{{"code", code}, {"indent", 0}, {"parameters", args}, {"plugin", true}}});
    TrackedVector<std::shared_ptr<IEventCommand>> commands;
    CommandRows::parseList(input, commands);
    auto saved = Json::array();
    CommandParser::serialize(saved, commands);
    auto fractional = args;
    fractional.front() = 1.5;
    return saved == input && !validCommandParameters(code, fractional);
  };

  const auto exchange = magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event);
  const auto move = EventCode::Set_Event_Location;
  return check(move, {1, exchange, 2}) && check(move, {1, exchange, 2, nullptr}) && check(move, {1, exchange, 2, nullptr, magic_enum::enum_integer(Direction::Down), "extra"}) &&
         check(move, {1, magic_enum::enum_integer(TransferMode::Direct), 3, 4}) && check(EventCode::Transfer_Player, {0.0, 2.0, 0.0, 17.0, 6.0, 1.0, "extra"}) &&
         check(EventCode::Set_Vehicle_Location, {1.0, 0.0, 2.0, 0.0, 17.0}) && check(EventCode::Set_Event_Location, {1.0, 0.0, 3.0, 4.0, 2.0}) && check(EventCode::Show_Animation, {1.0, 2.0, false}) &&
         check(EventCode::Show_Balloon_Icon, {1.0, 4.0, false, "extra"}) && check(EventCode::Get_Location_Info, {3.0, 6.0, 0.0, 0.0, 17.0}) &&
         check(EventCode::Get_Location_Info, {3.0, 6.0, 2.0, 1.0, nullptr, "extra"});
}

bool checkRouteTargets() {
  using Json = nlohmann::ordered_json;
  constexpr auto code = magic_enum::enum_integer(EventCode::Set_Movement_Route);
  const Json stop{{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"parameters", Json::array()}};
  const Json route{{"list", Json::array({stop})}};
  for (const auto& target : {Json(-1.0), Json(0.0), Json(1), Json(1.0)}) {
    const Json args = Json::array({target, route, "extension"});
    if (!validCommandParameters(code, args) || rpgm::movementRouteTarget(args) != target.get<int>()) {
      return false;
    }
  }

  const std::array invalid{Json(-2), Json(1.5), Json(4294967296ULL), Json("1"), Json(true), Json(nullptr)};
  return std::ranges::all_of(invalid, [&](const Json& target) {
    const Json args = Json::array({target, route});
    return !validCommandParameters(code, args) && !rpgm::movementRouteTarget(args);
  });
}

bool checkImportedMessage() {
  using Json = nlohmann::ordered_json;
  constexpr auto message = magic_enum::enum_integer(EventCode::Show_Text);
  constexpr auto line = magic_enum::enum_integer(EventCode::Next_Text);
  const Json header{{"code", static_cast<double>(message)}, {"indent", 1.0}, {"parameters", {"", 0, 0, 2}}};
  const Json text{{"code", static_cast<double>(line)}, {"indent", 1.0}, {"parameters", {"Hello"}}, {"plugin", true}};
  auto input = Json::array({header, text});
  rpgm::EventCommandDraft draft;
  draft.open(header);
  if (draft.code() != message || draft.picking() || draft.modified() || draft.record().dump() != header.dump()) {
    return false;
  }

  const rpgm::CommandSequence sequence(input);
  const auto block = sequence.block(1);
  if (block.first != 0 || block.last != 1 || !rpgm::mapData::validEventCommands(input)) {
    return false;
  }

  CommandRows rows;
  rows.parse(input);
  if (rows.command(0) == nullptr || rows.command(1) != rows.command(0) || rows.at(1).indent != 1) {
    return false;
  }

  TrackedVector<std::shared_ptr<IEventCommand>> commands;
  CommandRows::parseList(input, commands);
  auto saved = Json::array();
  CommandParser::serialize(saved, commands);
  if (commands.size() != 1 || saved != input) {
    return false;
  }

  for (const auto& invalid : {Json(line + 0.5), Json(4294967296ULL + line), Json(std::to_string(line)), Json(true)}) {
    auto child = text;
    child.at("code") = invalid;
    draft.open(child);
    rows.parse(Json::array({header, child}));
    if (draft.picking() || draft.code() >= 0 || rows.command(0) == nullptr || rows.command(1) != nullptr || rows.selectionRow(1) != 1) {
      return false;
    }
  }

  return true;
}

bool checkCommandMetadata() {
  using Json = nlohmann::ordered_json;
  for (const bool mz : {false, true}) {
    for (const auto type : magic_enum::enum_values<EventCode>()) {
      const auto code = magic_enum::enum_integer(type);
      rpgm::EventCommandDraft draft;
      draft.open(Json::object());
      if (!draft.select(code, mz) || CommandRows::continuationOwner(type)) {
        continue;
      }

      auto& row = draft.record();
      row.emplace("extension", Json{{"command", code}, {"mz", mz}});
      TrackedVector<std::shared_ptr<IEventCommand>> commands;
      CommandRows::parseList(Json::array({row}), commands);
      auto saved = Json::array();
      CommandParser::serialize(saved, commands);
      if (saved.empty() || !saved.front().contains("extension") || saved.front().at("extension") != row.at("extension")) {
        std::println(stderr, "Lost metadata on {}", magic_enum::enum_name(type));
        return false;
      }

      auto& args = row.at("parameters");
      if (mz && type == EventCode::Scroll_Map) {
        args.back() = true;
      }

      args.push_back("plugin");
      args.push_back(Json{{"value", code}});
      commands.clear();
      CommandRows::parseList(Json::array({row}), commands);
      saved.clear();
      CommandParser::serialize(saved, commands);
      // Audio records serialize keys in a different order. Only array order is significant.
      if (saved.empty() || nlohmann::json(saved.front().at("parameters")) != nlohmann::json(args)) {
        std::println(stderr, "Changed trailing operands on {}", magic_enum::enum_name(type));
        return false;
      }
    }
  }

  const auto route = Json::array({{{"code", magic_enum::enum_integer(EventCode::Move_Down)}, {"extension", "step"}}});
  auto saved = Json::array();
  CommandParser::serialize(saved, CommandParser{}.parse(route), true);
  auto expected = route;
  expected.front().emplace("indent", nullptr);
  return saved == expected;
}

bool checkChoiceExtensions() {
  using Json = nlohmann::ordered_json;
  constexpr int cancelBranch = -2;
  const auto choices = Json::array({"Yes", "No"});
  const auto row = [](EventCode code, Json args, int indent = 0) {
    return Json{{"code", magic_enum::enum_integer(code)}, {"indent", indent}, {"parameters", std::move(args)}};
  };

  const auto roundTrip = [](const Json& input) {
    auto saved = Json::array();
    CommandParser::serialize(saved, CommandParser{}.parse(input));
    return saved;
  };

  const auto compact = Json::array({row(EventCode::Show_Choices, {choices, cancelBranch})});
  const int right = magic_enum::enum_integer(ChoiceWindowPosition::Right);
  const int window = magic_enum::enum_integer(TextBackground::Window);
  if (roundTrip(compact) != compact || roundTrip(Json::array({row(EventCode::Show_Choices, {choices, cancelBranch, 0, right, window})})) != compact) {
    return false;
  }

  auto input = Json::array({
      row(EventCode::Show_Choices, {choices, cancelBranch, 0, right, window, "options", true}),
      row(EventCode::When_Selected, {0, "Yes", "first"}),
      row(EventCode::Input_Number, {1, 3, "digits"}, 1),
      row(EventCode::Event_Dummy, Json::array(), 1),
      row(EventCode::When_Selected, {1, "No", "second"}),
      row(EventCode::Event_Dummy, Json::array(), 1),
      row(EventCode::When_Cancel, {"cancel"}),
      row(EventCode::Event_Dummy, Json::array(), 1),
      row(EventCode::End_del_ShowChoices, {"end"}),
      row(EventCode::Event_Dummy, Json::array()),
  });
  for (auto& command : input) {
    if (command.at("code") != magic_enum::enum_integer(EventCode::Event_Dummy)) {
      command.emplace("plugin", Json(command.at("parameters").back()));
    }
  }

  auto saved = roundTrip(input);
  if (saved != input) {
    return false;
  }

  auto header = saved.front();
  header.at("parameters").front().front() = "Accept";
  rpgm::CommandSequence sequence(saved);
  if (sequence.replace(0, header) != 0) {
    return false;
  }

  input.front() = header;
  input.at(1).at("parameters").at(1) = "Accept";
  return saved == input && roundTrip(saved) == input;
}

bool checkPageEdits() {
  PageListener listener;
  EventPage page;
  const EventPage original = page;
  page.nameModified().connect<&PageListener::changed>(&listener);
  constexpr std::string_view source = "Gate (extension)";
  page.setName(source.substr(0, 4));
  page.nameModified().disconnect(&listener);
  if (listener.name != "Gate" || listener.name != page.name() || original == page || page == original) {
    return false;
  }

  page.setName("Second edit");
  page.restoreOriginal();
  if (page != original || nlohmann::ordered_json(page).contains("name")) {
    return false;
  }

  page.setName("Arrival");
  page.acceptChanges();
  const EventPage saved = page;
  page.setName("Departure");
  page.restoreOriginal();
  if (page != saved || page.name() != "Arrival") {
    return false;
  }

  page.setWalkAnime(false);
  const EventPage stopped = page;
  if (page != stopped || page == saved || saved == page) {
    return false;
  }

  page.conditions().setSelfSwitchValid(true);
  return page != stopped && stopped != page;
}

template <typename Command>
bool checkDefaults(bool mz, const nlohmann::ordered_json& expected) {
  const Command command;
  auto args = nlohmann::ordered_json::array();
  command.serializeParameters(args);
  rpgm::EventCommandDraft draft;
  draft.open(nlohmann::ordered_json::object());
  const auto code = magic_enum::enum_integer(command.code());
  return args == expected && draft.select(code, mz) && draft.parameters() == args && validCommandParameters(code, args);
}

bool checkDraft(const IEventCommand& initial, const IEventCommand& edited, EventCode alternate, bool mz) {
  using Json = nlohmann::ordered_json;
  const auto code = magic_enum::enum_integer(initial.code());
  auto defaults = Json::array();
  initial.serializeParameters(defaults);

  rpgm::EventCommandDraft draft;
  draft.open(Json::object());
  if (!draft.select(code, mz) || draft.parameters() != defaults) {
    return false;
  }

  auto saved = draft.record();
  auto& values = saved.at("parameters");
  values.clear();
  edited.serializeParameters(values);
  values.push_back("extension");

  draft.open(saved);
  draft.update(edited);
  return draft.select(magic_enum::enum_integer(alternate), mz) && draft.select(code, mz) && draft.record() == saved && !draft.modified();
}
} // namespace

int main() {
  constexpr auto comparison = VariableComparisonType::GreaterThanOrEqualTo;
  static_assert(magic_enum::enum_integer(comparison) == 1);
  static_assert(magic_enum::enum_integer(GoldComparisonType::GreaterThanOrEqualTo) == 0);
  rpgm::i18n::setTranslator([](std::string_view source) {
    return std::string{"translated "} + std::string{source};
  });

  const bool translated =
      DecodeEnumName(comparison) == "translated ≥" && UndectorateEnumName(comparison) == "translated Greater than or Equal to" && EnumIdentifier(comparison) == "GreaterthanorEqualto";
  rpgm::i18n::setTranslator(nullptr);
  if (!translated || DecodeEnumName(comparison) != "≥" || DecodeEnumName(VariableControlOperation::Add) != "+=") {
    std::println(stderr, "Generated enum labels, lookup keys or translation refresh changed");
    return EXIT_FAILURE;
  }

  if (!checkImportedWeather()) {
    std::println(stderr, "Imported weather changed during a power edit");
    return EXIT_FAILURE;
  }

  if (!checkInventoryEdit<ChangeGoldCommand>() || !checkInventoryEdit<ChangeItemsCommand>() || !checkInventoryEdit<ChangeWeaponsCommand>() || !checkInventoryEdit<ChangeArmorsCommand>()) {
    std::println(stderr, "Inventory edit changed plugin operands");
    return EXIT_FAILURE;
  }

  if (!checkVariableOperands()) {
    std::println(stderr, "Variable edits changed the range, operand or plugin fields");
    return EXIT_FAILURE;
  }

  if (!checkControlRanges()) {
    std::println(stderr, "Imported range endpoints changed unexpectedly");
    return EXIT_FAILURE;
  }

  if (!checkCompactTransfers()) {
    std::println(stderr, "Compact transfer lost its destination or transition");
    return EXIT_FAILURE;
  }

  if (!checkImportedLocations()) {
    std::println(stderr, "Imported location or animation fields changed during parsing");
    return EXIT_FAILURE;
  }

  if (!checkRouteTargets()) {
    std::println(stderr, "Movement route target validation failed");
    return EXIT_FAILURE;
  }

  if (!checkImportedMessage()) {
    std::println(stderr, "Imported message lost its draft or continuation");
    return EXIT_FAILURE;
  }

  if (!checkCommandMetadata()) {
    return EXIT_FAILURE;
  }

  if (!checkChoiceExtensions()) {
    std::println(stderr, "Choice and number input extensions changed during editing");
    return EXIT_FAILURE;
  }

  if (!checkPageEdits()) {
    std::println(stderr, "Event page names, cancellation or equality failed");
    return EXIT_FAILURE;
  }

  using Json = nlohmann::ordered_json;
  using Pairs = rpgm::CommandPairs;

  const auto showAnimation = magic_enum::enum_integer(EventCode::Show_Animation);
  const auto overflow = std::numeric_limits<Json::number_unsigned_t>::max();
  if (!validCommandParameters(showAnimation, Json::array({-1, 2, true})) || validCommandParameters(showAnimation, Json::array({overflow, 2, true}))) {
    return EXIT_FAILURE;
  }

  const int selectItem = magic_enum::enum_integer(EventCode::Select_Item);
  if (validCommandParameters(selectItem, Json::array()) || validCommandParameters(selectItem, Json{1, "bad"}) || validCommandParameters(selectItem, Json{1, overflow})) {
    return EXIT_FAILURE;
  }

  for (const auto& args : {Json{1}, Json{1, 0}, Json{1, 0, "extra"}, Json{1, magic_enum::enum_integer(ItemType::Key_Item)}}) {
    if (!validCommandParameters(selectItem, args)) {
      return EXIT_FAILURE;
    }

    const auto rows = Json::array({{{"code", selectItem}, {"indent", 0}, {"parameters", args}}});
    const auto commands = CommandParser{}.parse(rows);
    const auto selection = std::dynamic_pointer_cast<SelectItemCommand>(commands.at(0));
    if (!selection || selection->type != ItemType::Key_Item) {
      return EXIT_FAILURE;
    }

    auto saved = Json::array();
    CommandParser::serialize(saved, commands);
    if (saved != rows) {
      return EXIT_FAILURE;
    }

    selection->type = ItemType::Hidden_Item_B;
    saved.clear();
    CommandParser::serialize(saved, commands);
    auto edited = args;
    if (edited.size() == 1) {
      edited.push_back(magic_enum::enum_integer(selection->type));
    } else {
      edited.at(1) = magic_enum::enum_integer(selection->type);
    }

    if (saved.at(0).at("parameters") != edited) {
      return EXIT_FAILURE;
    }
  }

  auto inventory = Json::array();
  for (const auto code : {EventCode::Change_Items, EventCode::Change_Weapons, EventCode::Change_Armors}) {
    for (const auto operation : magic_enum::enum_values<QuantityChangeOp>()) {
      for (const auto source : magic_enum::enum_values<QuantityChangeSource>()) {
        Json parameters = {3, magic_enum::enum_integer(operation), magic_enum::enum_integer(source), 7};
        if (code != EventCode::Change_Items) {
          parameters.push_back(true);
        }

        inventory.push_back({{"code", magic_enum::enum_integer(code)}, {"indent", 1}, {"parameters", parameters}});
      }
    }
  }

  auto savedInventory = Json::array();
  CommandParser::serialize(savedInventory, CommandParser{}.parse(inventory));
  if (savedInventory != inventory) {
    std::println("Inventory command round trip failed for {}", savedInventory.dump());
    return EXIT_FAILURE;
  }

  for (const bool mz : {false, true}) {
    if (!checkDefaults<ChangeActorImageCommand>(mz, {1, "", 0, "", 0, ""}) || !checkDefaults<ChangeVehicleImageCommand>(mz, {magic_enum::enum_integer(VehicleType::Boat), "", 0}) ||
        !checkDefaults<ChangeMenuAccessCommand>(mz, {magic_enum::enum_integer(AccessMode::Disable)}) || !checkDefaults<ChangeMapNameDisplayCommand>(mz, {magic_enum::enum_integer(ValueControl::ON)}) ||
        !checkDefaults<ChangeTransparencyCommand>(mz, {magic_enum::enum_integer(ValueControl::ON)}) || !checkDefaults<SetWeatherEffectCommand>(mz, {"none", 0, 0, false}) ||
        !checkDefaults<TintScreenCommand>(mz, {{0, 0, 0, 0}, 60, false})) {
      std::println(stderr, "Command defaults differ from the editor draft");
      return EXIT_FAILURE;
    }

    WaitCommand wait;
    wait.duration = 60;
    if (!checkDraft(WaitCommand{}, wait, EventCode::Move_Picture, mz)) {
      return EXIT_FAILURE;
    }

    ShakeScreenCommand shake;
    shake.power = 3;
    shake.speed = 8;
    shake.duration = 24;
    shake.waitForCompletion = false;
    if (!checkDraft(ShakeScreenCommand{}, shake, EventCode::Set_Weather_Effect, mz)) {
      return EXIT_FAILURE;
    }

    SetWeatherEffectCommand weather{};
    weather.effect = WeatherEffect::Rain;
    weather.power = 6;
    weather.duration = 60;
    weather.waitForCompletion = true;
    if (!checkDraft(SetWeatherEffectCommand{}, weather, EventCode::Wait, mz)) {
      return EXIT_FAILURE;
    }

    TintScreenCommand tint{};
    tint.color.r = -32;
    tint.color.gray = 64;
    tint.waitForCompletion = true;
    if (!checkDraft(TintScreenCommand{}, tint, EventCode::Wait, mz)) {
      return EXIT_FAILURE;
    }

    ShowPictureCommand shown;
    shown.imageName = "Background";
    shown.value1 = 0;
    shown.value2 = 48;
    if (!checkDraft(ShowPictureCommand{}, shown, EventCode::Move_Picture, mz)) {
      return EXIT_FAILURE;
    }

    MovePictureCommand picture;
    if (mz) {
      picture.easing = PictureEasing::Linear;
    }

    auto moved = picture;
    moved.x = 0;
    moved.y = 0;
    moved.waitForCompletion = true;
    if (!checkDraft(picture, moved, EventCode::Wait, mz)) {
      return EXIT_FAILURE;
    }
  }

  for (const auto mode : {
           std::optional<PictureEasing>{},
           std::optional{PictureEasing::Linear},
           std::optional{PictureEasing::SlowStart},
           std::optional{PictureEasing::SlowEnd},
           std::optional{PictureEasing::SlowStartAndEnd},
       }) {
    rpgm::EventCommandDraft draft;
    auto& command = draft.record();
    draft.open(Json::object());
    if (!draft.select(magic_enum::enum_integer(EventCode::Move_Picture), mode.has_value())) {
      return EXIT_FAILURE;
    }

    auto& values = command.at("parameters");
    values.at(1) = "";
    if (mode) {
      if (values.back() != magic_enum::enum_integer(PictureEasing::Linear)) {
        return EXIT_FAILURE;
      }

      values.back() = magic_enum::enum_integer(*mode);
    }

    values.push_back("extra");
    const auto rows = Json::array({Json{{"code", command.at("code")}, {"indent", command.at("indent")}, {"parameters", values}}});
    const auto parsed = CommandParser{}.parse(rows);
    auto out = Json::array();
    CommandParser::serialize(out, parsed);
    const auto* picture = parsed.empty() ? nullptr : dynamic_cast<const MovePictureCommand*>(parsed.front().get());
    if (out != rows || picture == nullptr || picture->easing != mode) {
      return EXIT_FAILURE;
    }
  }

  for (const auto& args : ConditionalBranchCommand::defaultParameters()) {
    if (!validCommandParameters(magic_enum::enum_integer(EventCode::Conditional_Branch), args)) {
      return EXIT_FAILURE;
    }

    constexpr auto code = magic_enum::enum_integer(EventCode::Conditional_Branch);
    for (std::size_t slot = 0; slot < args.size(); ++slot) {
      if (!args.at(slot).is_number_integer()) {
        continue;
      }

      auto imported = args;
      const double value = args.at(slot).get<double>();
      imported.at(slot) = value;
      if (!validCommandParameters(code, imported)) {
        return EXIT_FAILURE;
      }

      imported.at(slot) = value + 0.5;
      if (validCommandParameters(code, imported)) {
        return EXIT_FAILURE;
      }
    }

    const ConditionalBranchCommand branch(std::nullopt, args);
    auto restored = Json::array();
    branch.serializeParameters(restored);
    if (restored != args) {
      return EXIT_FAILURE;
    }
  }

  const auto timing = Json::array({ConditionType::Timer, 75, TimerComparisonType::LessThanOrEqualTo});
  const ConditionalBranchCommand condition(std::nullopt, timing);
  if (condition.timer.sec != 75 || condition.timer.comparison != TimerComparisonType::LessThanOrEqualTo) {
    return EXIT_FAILURE;
  }

  rpgm::EventCommandDraft timer;
  timer.open(Json::object());
  if (!timer.select(magic_enum::enum_integer(EventCode::Control_Timer), false)) {
    return EXIT_FAILURE;
  }

  timer.setTimer(TimerControl::Stop, 0, 0);
  if (timer.parameters() != Json::array({TimerControl::Stop})) {
    return EXIT_FAILURE;
  }

  timer.setTimer(TimerControl::Start, 1, 15);
  if (timer.parameters() != Json::array({TimerControl::Start, 75}) || !timer.hasValidParameters(1)) {
    return EXIT_FAILURE;
  }

  const auto source = Json::parse(R"json([
    {"code":101,"indent":0,"parameters":["",0,0,2]},
    {"code":401,"indent":0,"parameters":["First"]},
    {"code":401,"indent":0,"parameters":["Second"]},
    {"code":105,"indent":0,"parameters":[2,false]},
    {"code":405,"indent":0,"parameters":["Scroll"]},
    {"code":108,"indent":1,"parameters":["Comment"]},
    {"code":408,"indent":null,"parameters":["More"]},
    {"code":205,"indent":1,"parameters":[0,{"list":[{"code":1,"indent":null},{"code":0,"parameters":[]}],"repeat":false,"skippable":false,"wait":true}]},
    {"code":505,"indent":1,"parameters":[{"code":1,"indent":null}]},
    {"code":302,"indent":1,"parameters":[0,1,0,0,true]},
    {"code":605,"indent":1,"parameters":[1,2,1,50]},
    {"code":605,"indent":1,"parameters":[2,3,0,0]},
    {"code":355,"indent":0,"parameters":["start()"]},
    {"code":655,"indent":0,"parameters":["end()"]},
    {"code":357,"indent":0,"parameters":["Weather","wind","Wind",{"dir":"west"}]},
    {"code":657,"indent":0,"parameters":["Direction = west"]},
    {"code":0,"indent":0,"parameters":[]}
  ])json",
                                  nullptr, false);
  if (source.is_discarded()) {
    return EXIT_FAILURE;
  }

  auto annotated = source;
  for (auto& row : annotated) {
    row.emplace("extension", Json{{"value", row.at("parameters")}});
  }

  auto restored = Json::array();
  CommandParser::serialize(restored, CommandParser{}.parse(annotated));
  if (restored != annotated) {
    std::println(stderr, "Command metadata changed on an attached row");
    return EXIT_FAILURE;
  }

  auto draftRows = source;
  const rpgm::CommandSequence edits(draftRows);
  const auto message = edits.prepare(0);
  const auto scroll = edits.prepare(3);
  const auto insert = edits.prepare(0, true);
  if (!message || message->command != source.front() || message->dialogue != "First\nSecond" || !scroll || scroll->dialogue != "Scroll" || !insert || !insert->inserting() || draftRows != source) {
    return EXIT_FAILURE;
  }

  // The MZ speaker can be present but empty. MV has no fifth operand.
  for (const auto* speaker : {"", "Celeste"}) {
    auto dialogue = Json::array({source.front(), source.at(1)});
    dialogue.front().at("parameters").push_back(speaker);
    const auto target = rpgm::CommandSequence(dialogue).prepare(0);
    if (!target || target->command != dialogue.front() || target->dialogue != "First") {
      return EXIT_FAILURE;
    }

    auto saved = Json::array();
    CommandParser::serialize(saved, CommandParser{}.parse(dialogue));
    if (saved != dialogue) {
      std::println("Speaker lost in {}", saved.dump());
      return EXIT_FAILURE;
    }
  }

  auto extended = source;
  extended.front().at("parameters").push_back("Celeste");
  for (auto& row : extended) {
    if (row.at("code") != 0) {
      row.emplace("plugin", "metadata");
      row.at("parameters").push_back(Json{{"extra", row.at("code")}});
    }
  }

  TrackedVector<std::shared_ptr<IEventCommand>> grouped;
  CommandRows::parseList(extended, grouped);
  auto saved = Json::array();
  CommandParser::serialize(saved, grouped);
  if (saved != extended) {
    std::println("Extended groups changed during round trip: {}", saved.dump());
    return EXIT_FAILURE;
  }

  auto pluginRows = Json::array({source.at(source.size() - 3), source.at(source.size() - 2), source.back()});
  pluginRows.at(1).emplace("extension", "Weather");
  rpgm::CommandSequence sequence(pluginRows);
  auto change = pluginRows.front();
  auto& args = change.at("parameters");
  args.at(3).at("dir") = "north";
  if (sequence.replace(0, change) != 0 || pluginRows.at(1).at("parameters").front() != "Direction = north" || !pluginRows.at(1).contains("extension")) {
    return EXIT_FAILURE;
  }

  args.at(0) = "Lighting";
  if (sequence.replace(0, change) != 0 || pluginRows.at(1).at("parameters").front() != "dir = north" || pluginRows.at(1).contains("extension")) {
    return EXIT_FAILURE;
  }

  pluginRows.at(1).at("parameters").front() = "Lighting direction = north";
  args.at(1) = "glow";
  args.at(3).at("dir") = "east";
  if (sequence.replace(0, change) != 0 || pluginRows.size() != 3 || pluginRows.at(1).at("parameters").front() != "dir = east" || pluginRows.back() != source.back()) {
    return EXIT_FAILURE;
  }

  const auto commands = CommandParser{}.parse(source);
  auto output = Json::array();
  CommandParser::serialize(output, commands);
  bool passed = source == output;
  for (const auto& pair : Pairs::REGISTRATIONS) {
    if (pair.role != Pairs::Role::Continuation) {
      continue;
    }

    const Json header{{"code", magic_enum::enum_integer(pair.parent)}, {"indent", 0}, {"parameters", Json::array()}};
    const Json child{{"code", magic_enum::enum_integer(pair.child)}, {"indent", nullptr}, {"parameters", Json::array()}, {"slot", "original"}};
    const auto group = Json::array({header, child});
    for (const int depth : {0, 1}) {
      auto destination = Json::array({{{"code", magic_enum::enum_integer(EventCode::Wait)}, {"indent", depth}, {"parameters", {5}}}});
      rpgm::CommandSequence editor(destination);
      auto expected = group;
      if (depth != 0) {
        for (auto& row : expected) {
          row.at("indent") = depth;
        }
      }

      if (editor.insert(0, group) != 0 || editor.copy(0) != expected) {
        return EXIT_FAILURE;
      }

      auto malformed = group;
      malformed.back().at("indent") = "bad";
      const auto before = destination;
      if (editor.insert(0, malformed) >= 0 || destination != before) {
        return EXIT_FAILURE;
      }
    }

    const auto children = [&](const Json& list) {
      auto rows = Json::array();
      for (const auto& row : list) {
        if (row.at("code") == magic_enum::enum_integer(pair.child)) {
          rows.push_back(row);
        }
      }

      return rows;
    };

    const auto expected = children(source);
    const auto actual = children(output);
    if (expected.empty() || expected != actual) {
      std::println("Child {} expected {} got {}", magic_enum::enum_integer(pair.child), expected.dump(), actual.dump());
      passed = false;
    }
  }

  int count = 0;
  CommandParser::visitRows(commands, [&](const auto& command, int step) {
    if (step != count || std::cmp_greater_equal(step, source.size()) || source.at(step).at("code") != magic_enum::enum_integer(command->code())) {
      passed = false;
    }

    ++count;
  });

  if (!std::cmp_equal(count, source.size())) {
    return EXIT_FAILURE;
  }

  CommandRows rows;
  rows.parse(source);
  if (rows.at(6).indent != 1 || rows.command(6) == nullptr || rows.command(6) != rows.command(5)) {
    return EXIT_FAILURE;
  }

  auto malformed = source;
  malformed.at(1).at("parameters") = nullptr;
  TrackedVector<std::shared_ptr<IEventCommand>> sparse;
  CommandRows::parseList(malformed, sparse);
  int firstStep = -1;
  CommandParser::visitRows(sparse, [&](const auto& command, int step) {
    if (firstStep < 0) {
      firstStep = step;
    }

    if (std::cmp_greater_equal(step, source.size()) || source.at(step).at("code") != magic_enum::enum_integer(command->code())) {
      passed = false;
    }
  });

  if (firstStep != 3) {
    return EXIT_FAILURE;
  }

  return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
