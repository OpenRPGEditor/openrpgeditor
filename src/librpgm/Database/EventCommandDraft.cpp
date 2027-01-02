#include "Database/EventCommandDraft.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/ChangeActorImage.hpp"
#include "Database/EventCommands/ChangeArmors.hpp"
#include "Database/EventCommands/ChangeEnemyHP.hpp"
#include "Database/EventCommands/ChangeEnemyMP.hpp"
#include "Database/EventCommands/ChangeEnemyState.hpp"
#include "Database/EventCommands/ChangeEnemyTP.hpp"
#include "Database/EventCommands/ChangeGold.hpp"
#include "Database/EventCommands/ChangeMapDisplayName.hpp"
#include "Database/EventCommands/ChangeMenuAccess.hpp"
#include "Database/EventCommands/ChangeTransparency.hpp"
#include "Database/EventCommands/ChangeVehicleImage.hpp"
#include "Database/EventCommands/ChangeWindowColor.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/ControlSelfSwitch.hpp"
#include "Database/EventCommands/ControlSwitches.hpp"
#include "Database/EventCommands/ControlTimer.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/EventCommands/EnemyRecoverAll.hpp"
#include "Database/EventCommands/ForceAction.hpp"
#include "Database/EventCommands/GetLocationInfo.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/MovePicture.hpp"
#include "Database/EventCommands/ScrollingText.hpp"
#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/EventCommands/SetWeatherEffect.hpp"
#include "Database/EventCommands/ShakeScreen.hpp"
#include "Database/EventCommands/ShowAnimation.hpp"
#include "Database/EventCommands/ShowBalloonIcon.hpp"
#include "Database/EventCommands/ShowPicture.hpp"
#include "Database/EventCommands/ShowText.hpp"
#include "Database/EventCommands/TintPicture.hpp"
#include "Database/EventCommands/TintScreen.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Database/EventCommands/Wait.hpp"
#include "Database/Globals.hpp"
#include "Database/PictureEasing.hpp"
#include "Utils/Translation.hpp"
#include <algorithm>
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace rpgm {
namespace {
using Json = nlohmann::ordered_json;

constexpr const char* trNoop(const char* source) noexcept {
  return source;
}

Json serializedParameters(const IEventCommand& command) {
  auto result = Json::array();
  command.serializeParameters(result);
  return result;
}

Json movePictureParameters(bool mz) {
  MovePictureCommand picture;

  if (mz) {
    picture.easing = PictureEasing::Linear;
  }

  return serializedParameters(picture);
}

const Json DEFAULT_AUDIO = {{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}};

struct Command {
  EventCode code;
  const char* name;
  Json defaults;
  Json (*createDefaults)() = nullptr;

  [[nodiscard]] bool hasSettings() const {
    return createDefaults != nullptr || !defaults.empty();
  }
};

// Only the parameters change when switching types. The owning event list
// manages indentation and the continuation records of multiline commands.
const std::vector<Command> COMMANDS{
    {
        .code = EventCode::Change_Weapons,
        .name = trNoop("Change Weapons"),
        .defaults = {1, magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase), magic_enum::enum_integer(QuantityChangeSource::Constant), 1, false},
    },
    {.code = EventCode::Change_Armors, .name = trNoop("Change Armors"), .defaults = serializedParameters(ChangeArmorsCommand{})},
    {.code = EventCode::Change_Party_Member, .name = trNoop("Change Party Member"), .defaults = {1, magic_enum::enum_integer(PartyMemberOperation::_plu__del_Add), false}},
    {.code = EventCode::Change_Save_Access, .name = trNoop("Change Save Access"), .defaults = {magic_enum::enum_integer(AccessMode::Disable)}},
    {.code = EventCode::Change_Menu_Access, .name = trNoop("Change Menu Access"), .defaults = serializedParameters(ChangeMenuAccessCommand{})},
    {.code = EventCode::Change_Encounter, .name = trNoop("Change Encounter"), .defaults = {magic_enum::enum_integer(AccessMode::Disable)}},
    {.code = EventCode::Change_Formation_Access, .name = trNoop("Change Formation Access"), .defaults = {magic_enum::enum_integer(AccessMode::Disable)}},
    {.code = EventCode::Change_Window_Color, .name = trNoop("Change Window Color"), .defaults = serializedParameters(ChangeWindowColorCommand{})},
    {
        .code = EventCode::Set_Vehicle_Location,
        .name = trNoop("Set Vehicle Location"),
        .createDefaults =
            [] {
              return serializedParameters(SetVehicleLocationCommand{});
            },
    },
    {.code = EventCode::Set_Event_Location, .name = trNoop("Set Event Location"), .defaults = {0, magic_enum::enum_integer(TransferMode::Direct), 0, 0, magic_enum::enum_integer(Direction::Retain)}},
    {.code = EventCode::Scroll_Map, .name = trNoop("Scroll Map"), .defaults = {magic_enum::enum_integer(Direction::Down), 1, magic_enum::enum_integer(MovementSpeed::Normal)}},
    {.code = EventCode::Get_on_fwsl_off_Vehicle, .name = trNoop("Get on/off Vehicle"), .defaults = Json::array()},
    {.code = EventCode::Change_Transparency, .name = trNoop("Change Transparency"), .defaults = serializedParameters(ChangeTransparencyCommand{})},
    {.code = EventCode::Show_Animation, .name = trNoop("Show Animation"), .defaults = serializedParameters(ShowAnimationCommand{})},
    {.code = EventCode::Show_Balloon_Icon, .name = trNoop("Show Balloon Icon"), .defaults = serializedParameters(ShowBalloonIconCommand{})},
    {.code = EventCode::Change_Player_Followers, .name = trNoop("Change Player Followers"), .defaults = {magic_enum::enum_integer(ValueControl::ON)}},
    {.code = EventCode::Gather_Followers, .name = trNoop("Gather Followers"), .defaults = Json::array()},
    {.code = EventCode::Tint_Screen, .name = trNoop("Tint Screen"), .defaults = serializedParameters(TintScreenCommand{})},
    {.code = EventCode::Flash_Screen, .name = trNoop("Flash Screen"), .defaults = {{255, 255, 255, 170}, 60, true}},
    {.code = EventCode::Shake_Screen, .name = trNoop("Shake Screen"), .defaults = serializedParameters(ShakeScreenCommand{})},
    {.code = EventCode::Show_Picture, .name = trNoop("Show Picture"), .defaults = serializedParameters(ShowPictureCommand{})},
    {
        .code = EventCode::Move_Picture,
        .name = trNoop("Move Picture"),
        .defaults = movePictureParameters(false),
    },
    {.code = EventCode::Rotate_Picture, .name = trNoop("Rotate Picture"), .defaults = {1, 0}},
    {.code = EventCode::Tint_Picture, .name = trNoop("Tint Picture"), .defaults = serializedParameters(TintPictureCommand{})},
    {.code = EventCode::Erase_Picture, .name = trNoop("Erase Picture"), .defaults = {1}},
    {.code = EventCode::Set_Weather_Effect, .name = trNoop("Set Weather Effect"), .defaults = serializedParameters(SetWeatherEffectCommand{})},
    {.code = EventCode::Play_Movie, .name = trNoop("Play Movie"), .defaults = {""}},
    {.code = EventCode::Change_Map_Display_Name, .name = trNoop("Change Map Display Name"), .defaults = serializedParameters(ChangeMapNameDisplayCommand{})},
    {.code = EventCode::Change_Tileset, .name = trNoop("Change Tileset"), .defaults = {1}},
    {.code = EventCode::Change_Battle_Back, .name = trNoop("Change Battle Back"), .defaults = {"", ""}},
    {.code = EventCode::Change_Parallax, .name = trNoop("Change Parallax"), .defaults = {"", false, false, 0, 0}},
    {.code = EventCode::Get_Location_Info, .name = trNoop("Get Location Info"), .defaults = serializedParameters(GetLocationInfoCommand{})},
    {.code = EventCode::Shop_Processing, .name = trNoop("Shop Processing"), .defaults = {magic_enum::enum_integer(ShopType::Item), 1, magic_enum::enum_integer(PriceType::Standard), 0, false}},
    {.code = EventCode::Name_Input_Processing, .name = trNoop("Name Input Processing"), .defaults = {1, 8}},
    {
        .code = EventCode::Change_HP,
        .name = trNoop("Change HP"),
        .defaults =
            {
                magic_enum::enum_integer(ActorComparisonSource::Fixed),
                1,
                magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase),
                magic_enum::enum_integer(QuantityChangeSource::Constant),
                1,
                false,
            },
    },
    {
        .code = EventCode::Change_MP,
        .name = trNoop("Change MP"),
        .defaults =
            {
                magic_enum::enum_integer(ActorComparisonSource::Fixed),
                1,
                magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase),
                magic_enum::enum_integer(QuantityChangeSource::Constant),
                1,
            },
    },
    {
        .code = EventCode::Change_State,
        .name = trNoop("Change State"),
        .defaults = {magic_enum::enum_integer(ActorComparisonSource::Fixed), 1, magic_enum::enum_integer(PartyMemberOperation::_plu__del_Add), 1},
    },
    {.code = EventCode::Recover_All, .name = trNoop("Recover All"), .defaults = {magic_enum::enum_integer(ActorComparisonSource::Fixed), 1}},
    {
        .code = EventCode::Change_EXP,
        .name = trNoop("Change EXP"),
        .defaults =
            {
                magic_enum::enum_integer(ActorComparisonSource::Fixed),
                1,
                magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase),
                magic_enum::enum_integer(QuantityChangeSource::Constant),
                1,
                false,
            },
    },
    {
        .code = EventCode::Change_Level,
        .name = trNoop("Change Level"),
        .defaults =
            {
                magic_enum::enum_integer(ActorComparisonSource::Fixed),
                1,
                magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase),
                magic_enum::enum_integer(QuantityChangeSource::Constant),
                1,
                false,
            },
    },
    {
        .code = EventCode::Change_Parameter,
        .name = trNoop("Change Parameter"),
        .defaults =
            {
                magic_enum::enum_integer(ActorComparisonSource::Fixed),
                1,
                magic_enum::enum_integer(ParameterSource::Max_HP),
                magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase),
                magic_enum::enum_integer(QuantityChangeSource::Constant),
                1,
            },
    },
    {
        .code = EventCode::Change_Skill,
        .name = trNoop("Change Skill"),
        .defaults = {magic_enum::enum_integer(ActorComparisonSource::Fixed), 1, magic_enum::enum_integer(SkillOperation::_plu__del_Learn), 1},
    },
    {.code = EventCode::Change_Equipment, .name = trNoop("Change Equipment"), .defaults = {1, 1, 0}},
    {.code = EventCode::Change_Name, .name = trNoop("Change Name"), .defaults = {1, ""}},
    {.code = EventCode::Change_Class, .name = trNoop("Change Class"), .defaults = {1, 1, false}},
    {.code = EventCode::Change_Actor_Images, .name = trNoop("Change Actor Images"), .defaults = serializedParameters(ChangeActorImageCommand{})},
    {.code = EventCode::Change_Vehicle_Image, .name = trNoop("Change Vehicle Image"), .defaults = serializedParameters(ChangeVehicleImageCommand{})},
    {.code = EventCode::Change_Nickname, .name = trNoop("Change Nickname"), .defaults = {1, ""}},
    {.code = EventCode::Change_Profile, .name = trNoop("Change Profile"), .defaults = {1, ""}},
    {
        .code = EventCode::Change_TP,
        .name = trNoop("Change TP"),
        .defaults =
            {
                magic_enum::enum_integer(ActorComparisonSource::Fixed),
                1,
                magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase),
                magic_enum::enum_integer(QuantityChangeSource::Constant),
                1,
            },
    },
    {.code = EventCode::Change_Enemy_HP, .name = trNoop("Change Enemy HP"), .defaults = serializedParameters(ChangeEnemyHPCommand{})},
    {.code = EventCode::Change_Enemy_MP, .name = trNoop("Change Enemy MP"), .defaults = serializedParameters(ChangeEnemyMPCommand{})},
    {.code = EventCode::Change_Enemy_State, .name = trNoop("Change Enemy State"), .defaults = serializedParameters(ChangeEnemyStateCommand{})},
    {.code = EventCode::Enemy_Recover_All, .name = trNoop("Enemy Recover All"), .defaults = serializedParameters(EnemyRecoverAllCommand{})},
    {.code = EventCode::Enemy_Appear, .name = trNoop("Enemy Appear"), .defaults = {0}},
    {.code = EventCode::Enemy_Transform, .name = trNoop("Enemy Transform"), .defaults = {0, 1}},
    {.code = EventCode::Show_Battle_Animation, .name = trNoop("Show Battle Animation"), .defaults = {0, 1, false}},
    {.code = EventCode::Force_Action, .name = trNoop("Force Action"), .defaults = serializedParameters(ForceActionCommand{})},
    {.code = EventCode::Abort_Battle, .name = trNoop("Abort Battle"), .defaults = Json::array()},
    {.code = EventCode::Change_Enemy_TP, .name = trNoop("Change Enemy TP"), .defaults = serializedParameters(ChangeEnemyTPCommand{})},
    {.code = EventCode::Show_Text, .name = trNoop("Show Text"), .defaults = serializedParameters(ShowTextCommand{})},
    {.code = EventCode::Next_Text, .name = trNoop("Text"), .defaults = serializedParameters(NextTextCommand{})},
    {
        .code = EventCode::Show_Choices,
        .name = trNoop("Show Choices"),
        .defaults = {{"Yes", "No"}, 1, 0, magic_enum::enum_integer(ChoiceWindowPosition::Right), magic_enum::enum_integer(TextBackground::Window)},
    },
    {.code = EventCode::Input_Number, .name = trNoop("Input Number"), .defaults = {1, 1}},
    {.code = EventCode::Select_Item, .name = trNoop("Select Item"), .defaults = {1, magic_enum::enum_integer(ItemType::Key_Item)}},
    {.code = EventCode::Show_Scrolling_Text, .name = trNoop("Show Scrolling Text"), .defaults = serializedParameters(ShowScrollTextCommand{})},
    {.code = EventCode::Next_Scrolling_Text, .name = trNoop("Scrolling Text"), .defaults = serializedParameters(NextScrollingTextCommand{})},
    {.code = EventCode::Comment, .name = trNoop("Comment"), .defaults = {""}},
    {.code = EventCode::Conditional_Branch, .name = trNoop("Conditional Branch"), .defaults = serializedParameters(ConditionalBranchCommand{})},
    {.code = EventCode::Loop, .name = trNoop("Loop"), .defaults = Json::array()},
    {.code = EventCode::Break_Loop, .name = trNoop("Break Loop"), .defaults = Json::array()},
    {.code = EventCode::Exit_Event_Processing, .name = trNoop("Exit Event Processing"), .defaults = Json::array()},
    {.code = EventCode::Common_Event, .name = trNoop("Common Event"), .defaults = {1}},
    {.code = EventCode::Label, .name = trNoop("Label"), .defaults = {""}},
    {.code = EventCode::Jump_To_Label, .name = trNoop("Jump to Label"), .defaults = {""}},
    {.code = EventCode::Control_Switches, .name = trNoop("Control Switches"), .defaults = serializedParameters(ControlSwitches{})},
    {
        .code = EventCode::Control_Variables,
        .name = trNoop("Control Variables"),
        .defaults = serializedParameters(ControlVariables{}),
    },
    {.code = EventCode::Control_Self_Switch, .name = trNoop("Control Self Switch"), .defaults = serializedParameters(ControlSelfSwitchCommand{})},
    {.code = EventCode::Control_Timer, .name = trNoop("Control Timer"), .defaults = serializedParameters(ControlTimerCommand{})},
    {.code = EventCode::Change_Gold, .name = trNoop("Change Gold"), .defaults = serializedParameters(ChangeGoldCommand{})},
    {
        .code = EventCode::Change_Items,
        .name = trNoop("Change Items"),
        .defaults = {1, magic_enum::enum_integer(QuantityChangeOp::_plu__del_Increase), magic_enum::enum_integer(QuantityChangeSource::Constant), 1},
    },
    {.code = EventCode::Change_Battle_BGM, .name = trNoop("Change Battle BGM"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Change_Victory_ME, .name = trNoop("Change Victory ME"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Change_Defeat_ME, .name = trNoop("Change Defeat ME"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Change_Vehicle_BGM, .name = trNoop("Change Vehicle BGM"), .defaults = Json::array({magic_enum::enum_integer(VehicleType::Boat), DEFAULT_AUDIO})},
    {
        .code = EventCode::Transfer_Player,
        .name = trNoop("Transfer Player"),
        .createDefaults =
            [] {
              return serializedParameters(TransferPlayerCommand{});
            },
    },
    {
        .code = EventCode::Set_Movement_Route,
        .name = trNoop("Set Movement Route"),
        .defaults = Json::array(
            {-1, {{"list", Json::array({{{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"parameters", Json::array()}}})}, {"repeat", false}, {"skippable", false}, {"wait", true}}}),
    },
    {.code = EventCode::Erase_Event, .name = trNoop("Erase Event"), .defaults = Json::array()},
    {.code = EventCode::Fadeout_Screen, .name = trNoop("Fadeout Screen"), .defaults = Json::array()},
    {.code = EventCode::Fadein_Screen, .name = trNoop("Fadein Screen"), .defaults = Json::array()},
    {.code = EventCode::Wait, .name = trNoop("Wait"), .defaults = serializedParameters(WaitCommand{})},
    {.code = EventCode::Play_BGM, .name = trNoop("Play BGM"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Fadeout_BGM, .name = trNoop("Fadeout BGM"), .defaults = {10}},
    {.code = EventCode::Save_BGM, .name = trNoop("Save BGM"), .defaults = Json::array()},
    {.code = EventCode::Resume_BGM, .name = trNoop("Resume BGM"), .defaults = Json::array()},
    {.code = EventCode::Play_BGS, .name = trNoop("Play BGS"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Fadeout_BGS, .name = trNoop("Fadeout BGS"), .defaults = {10}},
    {.code = EventCode::Play_ME, .name = trNoop("Play ME"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Play_SE, .name = trNoop("Play SE"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Stop_SE, .name = trNoop("Stop SE"), .defaults = Json::array()},
    {.code = EventCode::Battle_Processing, .name = trNoop("Battle Processing"), .defaults = {magic_enum::enum_integer(BattleProcessType::Direct_designation), 1, false, false}},
    {.code = EventCode::Open_Menu_Screen, .name = trNoop("Open Menu Screen"), .defaults = Json::array()},
    {.code = EventCode::Open_Save_Screen, .name = trNoop("Open Save Screen"), .defaults = Json::array()},
    {.code = EventCode::Game_Over, .name = trNoop("Game Over"), .defaults = Json::array()},
    {.code = EventCode::Return_To_Title_Screen, .name = trNoop("Return to Title Screen"), .defaults = Json::array()},
    {.code = EventCode::Script, .name = trNoop("Script"), .defaults = {""}},
    {.code = EventCode::Plugin_Command_del_MV, .name = trNoop("Plugin Command (MV)"), .defaults = {""}},
    {.code = EventCode::Plugin_Command_del_MZ, .name = trNoop("Plugin Command (MZ)"), .defaults = {"", "", "", Json::object()}},
};

const Command* definition(int code) {
  const auto it = std::ranges::find(COMMANDS, static_cast<EventCode>(code), &Command::code);
  return it == COMMANDS.end() ? nullptr : &*it;
}

bool plainText(EventCode code) {
  return code == EventCode::Next_Text || code == EventCode::Next_Scrolling_Text || code == EventCode::Comment || code == EventCode::Next_Comment || code == EventCode::Script ||
         code == EventCode::Next_Script || code == EventCode::Plugin_Command_del_MV || code == EventCode::Label || code == EventCode::Jump_To_Label;
}

} // namespace

EventCommandDraft::Json& EventCommandDraft::parameters() {
  const auto found = m_record.find("parameters");
  if (found != m_record.end()) {
    return *found;
  }

  return m_record.emplace("parameters", Json::array()).first.value();
}

const EventCommandDraft::Json& EventCommandDraft::parameters() const {
  static const Json empty = Json::array();
  const auto found = m_record.find("parameters");
  return found == m_record.end() ? empty : *found;
}

void EventCommandDraft::update(const IEventCommand& command) {
  if (command.code() != type()) {
    return;
  }

  const auto values = serializedParameters(command);
  auto& args = parameters();
  if (args.is_array() && args.size() >= values.size()) {
    std::ranges::copy(values, args.begin());
  }
}

bool EventCommandDraft::setControlRange(int first, int last) {
  if ((type() != EventCode::Control_Switches && type() != EventCode::Control_Variables) || first < 1 || last < 1 || !validCommandParameters(code(), std::as_const(*this).parameters())) {
    return false;
  }

  auto& args = parameters();
  // Keep imported whole decimals intact when only the other endpoint changes.
  if (args.at(0) != first) {
    args.at(0) = first;
  }

  if (args.at(1) != last) {
    args.at(1) = last;
  }

  return first <= last;
}

void EventCommandDraft::setVariableOperand(const ControlVariables& command) {
  if (type() != command.code() || !validCommandParameters(code(), std::as_const(*this).parameters()) || !magic_enum::enum_contains(command.operation) || !magic_enum::enum_contains(command.operand)) {
    return;
  }

  auto& args = parameters();
  auto next = serializedParameters(command);
  constexpr std::size_t operation = 2;
  constexpr std::size_t operand = 3;
  if (args.at(operand) == next.at(operand)) {
    for (std::size_t index = operation; index < next.size(); ++index) {
      if (args.at(index) != next.at(index)) {
        args.at(index) = std::move(next.at(index));
      }
    }

    return;
  }

  // Only the operand kind determines its width. Let the model serializer
  // locate the plugin fields without copying the previous script.
  ControlVariables previous;
  args.at(operand).get_to(previous.operand);
  const auto end = serializedParameters(previous).size();
  next.at(0) = args.at(0);
  next.at(1) = args.at(1);
  for (std::size_t index = end; index < args.size(); ++index) {
    next.push_back(std::move(args.at(index)));
  }

  args = std::move(next);
}

void EventCommandDraft::setSwitch(ValueControl value) {
  const auto& args = std::as_const(*this).parameters();
  if (!validCommandParameters(code(), args)) {
    return;
  }

  if (type() == EventCode::Control_Switches) {
    constexpr auto operation = 2;
    parameters().at(operation) = value;
  } else if (type() == EventCode::Control_Self_Switch) {
    ControlSelfSwitchCommand command(std::nullopt, args);
    command.turnOff = value;
    update(command);
  }
}

void EventCommandDraft::setTimer(TimerControl control, int minutes, int seconds) {
  constexpr int secondsPerMinute = 60;
  constexpr int maxMinutes = 99;
  if (type() != EventCode::Control_Timer || minutes < 0 || minutes > maxMinutes || seconds < 0 || seconds >= secondsPerMinute) {
    return;
  }

  auto& args = parameters();
  ControlTimerCommand timer;
  timer.control = control;
  timer.seconds = (minutes * secondsPerMinute) + seconds;
  auto updated = serializedParameters(timer);
  // Keep extension slots stable on extended commands, including the inactive duration.
  if (args.is_array() && args.size() > 2) {
    updated.insert(updated.end(), args.begin() + static_cast<Json::difference_type>(updated.size()), args.end());
  }

  args = std::move(updated);
}

bool EventCommandDraft::validRandomRange() const {
  if (type() != EventCode::Control_Variables || !validCommandParameters(code(), parameters())) {
    return false;
  }

  const ControlVariables variables(std::nullopt, parameters());
  return variables.operand != VariableControlOperand::Random || variables.random.min <= variables.random.max;
}

bool EventCommandDraft::hasValidParameters(int maxId) const {
  const auto& args = parameters();
  if (!validCommandParameters(code(), args)) {
    return false;
  }

  const auto command = type();
  if (plainText(command)) {
    return true;
  }

  const auto id = [maxId](int value) {
    return value >= 1 && value <= maxId;
  };
  const auto between = [](auto value, auto low, auto high) {
    return value >= low && value <= high;
  };
  switch (command) {
  case EventCode::Show_Scrolling_Text:
    return between(ShowScrollTextCommand(std::nullopt, args).speed, 1, 8);
  case EventCode::Show_Text: {
    const ShowTextCommand message(std::nullopt, args);
    return between(message.faceIndex, 0, 7) && between(message.background, TextBackground::Window, TextBackground::Transparent) &&
           between(message.position, TextWindowPosition::Top, TextWindowPosition::Bottom);
  }
  case EventCode::Control_Variables: {
    const ControlVariables variables(std::nullopt, args);
    if (!id(variables.start) || !id(variables.end) || !between(variables.operation, VariableControlOperation::_set__del_Set, VariableControlOperation::_mod__del_Mod)) {
      return false;
    }

    constexpr int maxValue = 99999999;
    switch (variables.operand) {
    case VariableControlOperand::Constant:
      return between(variables.constant, -maxValue, maxValue);
    case VariableControlOperand::Variable:
      return id(variables.variable);
    case VariableControlOperand::Random:
      return between(variables.random.min, -maxValue, maxValue) && between(variables.random.max, -maxValue, maxValue);
    case VariableControlOperand::Game_Data:
      return between(magic_enum::enum_integer(variables.gameData.type), magic_enum::enum_integer(GameDataType::Item), LAST_CATEGORY) && between(variables.gameData.value, -1, maxId) &&
             between(variables.gameData.rawSource, 0, 9999);
    case VariableControlOperand::Script:
      return true;
    }

    return false;
  }
  case EventCode::Control_Switches: {
    const ControlSwitches switches(std::nullopt, args);
    return id(switches.start) && id(switches.end) && switches.start <= switches.end && between(switches.turnOff, ValueControl::ON, ValueControl::OFF);
  }
  case EventCode::Control_Self_Switch: {
    const ControlSelfSwitchCommand self(std::nullopt, args);
    return between(self.turnOff, ValueControl::ON, ValueControl::OFF) && self.selfSw.size() == 1 && between(self.selfSw.front(), 'A', 'D');
  }
  case EventCode::Control_Timer: {
    const ControlTimerCommand timer(std::nullopt, args);
    return between(timer.seconds, 0, 5999);
  }
  case EventCode::Wait:
    return between(WaitCommand(std::nullopt, args).duration, 1, 9999);
  default:
    return false;
  }
}

std::string EventCommandDraft::caption(int code) {
  if (const auto* command = definition(code); command != nullptr) {
    return i18n::tr(command->name);
  }

  if (code == magic_enum::enum_integer(EventCode::Next_Comment)) {
    return i18n::tr("Comment");
  }

  if (code == magic_enum::enum_integer(EventCode::Next_Script)) {
    return i18n::tr("Script");
  }

  return i18n::trFormat("Command {}", code);
}

bool EventCommandDraft::hasSettings(int code) {
  const auto* item = definition(code);
  return item != nullptr && item->hasSettings();
}

bool EventCommandDraft::immediate(int code) {
  const auto* item = definition(code);
  return item != nullptr && !item->hasSettings();
}

bool EventCommandDraft::modified() const {
  return m_record != m_original;
}

void EventCommandDraft::open(const Json& record) {
  m_drafts.clear();
  auto& current = m_record;
  current = record.is_object() ? record : Json::object();
  m_original = current;
  const int code = CommandRows::codeOf(current);
  m_picking = !current.contains("code") || code == magic_enum::enum_integer(EventCode::Event_Dummy);
  m_code = m_picking ? -1 : code;

  if (m_picking && !current.contains("indent")) {
    current.emplace("indent", 0);
  }
}

bool EventCommandDraft::select(int code, bool mz) {
  const auto* item = definition(code);
  if (item == nullptr || (!m_picking && m_code == code)) {
    return false;
  }

  auto& current = m_record;
  if (!m_picking) {
    m_drafts.insert_or_assign(m_code, current);
  }

  m_picking = false;
  m_code = code;
  const auto saved = m_drafts.find(code);
  if (saved != m_drafts.end()) {
    current = std::move(saved->second);
    m_drafts.erase(saved);
    return true;
  }

  Json parameters = item->createDefaults != nullptr ? item->createDefaults() : item->defaults;
  if (item->code == EventCode::Show_Choices) {
    parameters.at(0) = Json::array({i18n::tr("Yes"), i18n::tr("No")});
  } else if (mz && item->code == EventCode::Show_Text) {
    ShowTextCommand message;
    message.speaker.emplace();
    parameters = serializedParameters(message);
  } else if (mz && item->code == EventCode::Move_Picture) {
    parameters = movePictureParameters(true);
  } else if (mz && item->code == EventCode::Scroll_Map) {
    parameters.push_back(false);
  }

  current.update(Json{{"code", code}, {"parameters", std::move(parameters)}});
  return true;
}
} // namespace rpgm
