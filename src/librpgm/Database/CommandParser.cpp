#include "Database/CommandParser.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/CommandRows.hpp"
#include "Database/EventCode.hpp"
#include "Database/MovementParameters.hpp"

#include "Database/EventCommands.hpp"

#include "Database/EventCommands/Comment.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/EventCommands/Plugin.hpp"
#include "Database/EventCommands/Script.hpp"
#include "Database/EventCommands/ScrollingText.hpp"
#include "Database/EventCommands/SetMovementRoute.hpp"
#include "Database/EventCommands/ShopProcessing.hpp"
#include "Database/EventCommands/ShowText.hpp"
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <utility>
#include <vector>

using json = nlohmann::ordered_json;

EventCode CommandParser::nextEventCommand() const {
  if (index < 0 || static_cast<std::size_t>(index) + 1 >= parser.size()) {
    return EventCode::Event_Dummy;
  }

  const auto& next = parser.at(static_cast<std::size_t>(index) + 1);
  return magic_enum::enum_cast<EventCode>(CommandRows::codeOf(next)).value_or(EventCode::Event_Dummy);
}

TrackedVector<std::shared_ptr<IEventCommand>> CommandParser::parse(const json& data) {
  TrackedVector<std::shared_ptr<IEventCommand>> ret;
  parser = data;
  index = 0;

  // Preserve each physical row separately, including commands without operands.
  const auto preserveRow = [](IEventCommand& command, const json& row, std::size_t count) {
    const auto args = row.find("parameters");
    const bool hasParameters = args != row.end();
    const auto fields = 1U + row.contains("indent") + hasParameters;
    if (row.size() == fields && (!hasParameters || args->size() <= count)) {
      return;
    }

    auto extra = std::make_shared<json>(row);
    if (hasParameters) {
      auto& tail = extra->at("parameters");
      if (tail.is_array()) {
        tail.erase(tail.begin(), tail.begin() + static_cast<json::difference_type>(std::min(count, tail.size())));
      } else {
        extra->erase("parameters");
      }
    }

    command.m_extensions = std::move(extra);
  };

  const json emptyParameters;
  auto known = json::array();

  while (index < parser.size()) {
    const auto& head = currentCommand();
    EventCode code = EventCode::Event_Dummy;
    head.at("code").get_to(code);
    const auto args = head.find("parameters");
    const auto& parameters = args == head.end() ? emptyParameters : *args;
    const auto indent = head.value("indent", std::optional<int>{});
    std::optional<std::size_t> parameterCount;

    const auto parseGroup = [&]<typename Parent, typename Child>(std::vector<std::shared_ptr<Child>> Parent::* member, std::size_t headSize, std::size_t lineSize = 1) {
      auto parent = std::make_shared<Parent>(indent, parameters);
      parameterCount = headSize;
      auto& lines = parent.get()->*member;
      const auto continuation = rpgm::CommandPairs::continuation(code);
      while (continuation && nextEventCommand() == *continuation) {
        ++index;
        const auto& row = currentCommand();
        const auto operands = row.find("parameters");
        auto line = std::make_shared<Child>(row.value("indent", std::optional<int>{}), operands == row.end() ? emptyParameters : *operands);
        preserveRow(*line, row, lineSize);
        lines.push_back(std::move(line));
      }

      ret.push_back(std::move(parent));
    };

    switch (code) {
    case EventCode::Event_Dummy:
      ret.emplace_back(new EventDummy(indent));
      break;
    case EventCode::Show_Text:
      parseGroup(&ShowTextCommand::text, parameters.size() > 4 && parameters.at(4).is_string() ? 5 : 4);
      break;
    case EventCode::Show_Choices:
      ret.emplace_back(new ShowChoiceCommand(indent, parameters));
      parameterCount = ShowChoiceCommand::PARAMETER_COUNT;
      break;

    case EventCode::When_Selected:
      ret.emplace_back(new WhenSelectedCommand(indent, parameters));
      parameterCount = 2;
      break;
    case EventCode::When_Cancel:
      ret.emplace_back(new WhenCancelCommand(indent));
      parameterCount = 0;
      break;
    case EventCode::End_del_ShowChoices:
      ret.emplace_back(new ShowChoicesEndCommand(indent));
      parameterCount = 0;
      break;
    case EventCode::Input_Number:
      ret.emplace_back(new InputNumberCommand(indent, parameters));
      parameterCount = 2;
      break;
    case EventCode::Select_Item:
      ret.emplace_back(new SelectItemCommand(indent, parameters));
      parameterCount = 2;
      break;
    case EventCode::Show_Scrolling_Text:
      parseGroup(&ShowScrollTextCommand::text, 2);
      break;
    case EventCode::Comment:
      parseGroup(&CommentCommand::nextComments, 1);
      break;
    case EventCode::Conditional_Branch:
      ret.emplace_back(new ConditionalBranchCommand(indent, parameters));
      break;
    case EventCode::Else:
      ret.emplace_back(new ElseCommand(indent));
      break;
    case EventCode::Loop:
      ret.emplace_back(new LoopCommand(indent, parameters));
      break;
    case EventCode::Repeat_Above:
      ret.emplace_back(new RepeatAboveCommand(indent));
      break;
    case EventCode::Break_Loop:
      ret.emplace_back(new BreakLoopCommand(indent));
      break;
    case EventCode::Exit_Event_Processing:
      ret.emplace_back(new ExitEventProcessingCommand(indent));
      break;
    case EventCode::Common_Event:
      ret.emplace_back(new CommonEventCommand(indent, parameters));
      break;
    case EventCode::Label:
      ret.emplace_back(new LabelCommand(indent, parameters));
      break;
    case EventCode::Jump_To_Label:
      ret.emplace_back(new JumpToLabelCommand(indent, parameters));
      break;
    case EventCode::Control_Switches:
      ret.emplace_back(new ControlSwitches(indent, parameters));
      break;
    case EventCode::Control_Variables:
      ret.emplace_back(new ControlVariables(indent, parameters));
      break;
    case EventCode::Control_Self_Switch:
      ret.emplace_back(new ControlSelfSwitchCommand(indent, parameters));
      break;
    case EventCode::Control_Timer:
      ret.emplace_back(new ControlTimerCommand(indent, parameters));
      break;
    case EventCode::Change_Gold:
      ret.emplace_back(new ChangeGoldCommand(indent, parameters));
      break;
    case EventCode::Change_Items:
      ret.emplace_back(new ChangeItemsCommand(indent, parameters));
      break;
    case EventCode::Change_Weapons:
      ret.emplace_back(new ChangeWeaponsCommand(indent, parameters));
      break;
    case EventCode::Change_Armors:
      ret.emplace_back(new ChangeArmorsCommand(indent, parameters));
      break;
    case EventCode::Change_Party_Member:
      ret.emplace_back(new ChangePartyMemberCommand(indent, parameters));
      break;
    case EventCode::Change_Battle_BGM:
      ret.emplace_back(new ChangeBattleBGMCommand(indent, parameters));
      break;
    case EventCode::Change_Victory_ME:
      ret.emplace_back(new ChangeVictoryMECommand(indent, parameters));
      break;
    case EventCode::Change_Save_Access:
      ret.emplace_back(new ChangeSaveAccessCommand(indent, parameters));
      break;
    case EventCode::Change_Menu_Access:
      ret.emplace_back(new ChangeMenuAccessCommand(indent, parameters));
      break;
    case EventCode::Change_Encounter:
      ret.emplace_back(new ChangeEncounterDisableCommand(indent, parameters));
      break;
    case EventCode::Change_Formation_Access:
      ret.emplace_back(new ChangeFormationAccessCommand(indent, parameters));
      break;
    case EventCode::Change_Window_Color:
      ret.emplace_back(new ChangeWindowColorCommand(indent, parameters));
      break;
    case EventCode::Change_Defeat_ME:
      ret.emplace_back(new ChangeDefeatMECommand(indent, parameters));
      break;
    case EventCode::Change_Vehicle_BGM:
      ret.emplace_back(new ChangeVehicleBGMCommand(indent, parameters));
      break;
    case EventCode::Transfer_Player:
      ret.emplace_back(new TransferPlayerCommand(indent, parameters));
      parameterCount = 6;
      break;
    case EventCode::Set_Vehicle_Location:
      ret.emplace_back(new SetVehicleLocationCommand(indent, parameters));
      parameterCount = 5;
      break;
    case EventCode::Set_Event_Location:
      ret.emplace_back(new SetEventLocationCommand(indent, parameters));
      parameterCount = 5;
      break;
    case EventCode::Scroll_Map:
      ret.emplace_back(new ScrollMapCommand(indent, parameters));
      break;
    case EventCode::Set_Movement_Route:
      parseGroup(&SetMovementRouteCommand::editNodes, 2);
      break;
    case EventCode::Get_on_fwsl_off_Vehicle:
      ret.emplace_back(new GetOnOffVehicleCommand(indent));
      break;
    case EventCode::Change_Transparency:
      ret.emplace_back(new ChangeTransparencyCommand(indent, parameters));
      break;
    case EventCode::Show_Animation:
      ret.emplace_back(new ShowAnimationCommand(indent, parameters));
      parameterCount = 3;
      break;
    case EventCode::Show_Balloon_Icon:
      ret.emplace_back(new ShowBalloonIconCommand(indent, parameters));
      parameterCount = 3;
      break;
    case EventCode::Erase_Event:
      ret.emplace_back(new EraseEventCommand(indent));
      break;
    case EventCode::Change_Player_Followers:
      ret.emplace_back(new ChangePlayerFollowersCommand(indent, parameters));
      break;
    case EventCode::Gather_Followers:
      ret.emplace_back(new GatherFollowersCommand(indent));
      break;
    case EventCode::Fadeout_Screen:
      ret.emplace_back(new FadeoutScreenCommand(indent));
      break;
    case EventCode::Fadein_Screen:
      ret.emplace_back(new FadeinScreenCommand(indent));
      break;
    case EventCode::Tint_Screen:
      ret.emplace_back(new TintScreenCommand(indent, parameters));
      break;
    case EventCode::Flash_Screen:
      ret.emplace_back(new FlashScreenCommand(indent, parameters));
      break;
    case EventCode::Shake_Screen:
      ret.emplace_back(new ShakeScreenCommand(indent, parameters));
      break;
    case EventCode::Wait:
      ret.emplace_back(new WaitCommand(indent, parameters));
      break;
    case EventCode::Show_Picture:
      ret.emplace_back(new ShowPictureCommand(indent, parameters));
      break;
    case EventCode::Move_Picture:
      ret.emplace_back(new MovePictureCommand(indent, parameters));
      break;
    case EventCode::Rotate_Picture:
      ret.emplace_back(new RotatePictureCommand(indent, parameters));
      break;
    case EventCode::Tint_Picture:
      ret.emplace_back(new TintPictureCommand(indent, parameters));
      break;
    case EventCode::Set_Weather_Effect:
      ret.emplace_back(new SetWeatherEffectCommand(indent, parameters));
      break;
    case EventCode::Erase_Picture:
      ret.emplace_back(new ErasePictureCommand(indent, parameters));
      break;
    case EventCode::Play_BGM:
      ret.emplace_back(new PlayBGMCommand(indent, parameters));
      break;
    case EventCode::Fadeout_BGM:
      ret.emplace_back(new FadeoutBGM(indent, parameters));
      break;
    case EventCode::Save_BGM:
      ret.emplace_back(new SaveBGMCommand(indent));
      break;
    case EventCode::Resume_BGM:
      ret.emplace_back(new ResumeBGMCommand(indent));
      break;
    case EventCode::Play_BGS:
      ret.emplace_back(new PlayBGSCommand(indent, parameters));
      break;
    case EventCode::Fadeout_BGS:
      ret.emplace_back(new FadeoutBGS(indent, parameters));
      break;
    case EventCode::Play_ME:
      ret.emplace_back(new PlayMECommand(indent, parameters));
      break;
    case EventCode::Play_SE:
      ret.emplace_back(new PlaySECommand(indent, parameters));
      break;
    case EventCode::Stop_SE:
      ret.emplace_back(new StopSECommand(indent));
      break;
    case EventCode::Play_Movie:
      ret.emplace_back(new PlayMovieCommand(indent, parameters));
      break;
    case EventCode::Change_Map_Display_Name:
      ret.emplace_back(new ChangeMapNameDisplayCommand(indent, parameters));
      break;
    case EventCode::Change_Tileset:
      ret.emplace_back(new ChangeTilesetCommand(indent, parameters));
      break;
    case EventCode::Change_Battle_Back:
      ret.emplace_back(new ChangeBattlebackCommand(indent, parameters));
      break;
    case EventCode::Change_Parallax:
      ret.emplace_back(new ChangeParallaxCommand(indent, parameters));
      break;
    case EventCode::Get_Location_Info:
      ret.emplace_back(new GetLocationInfoCommand(indent, parameters));
      break;
    case EventCode::Battle_Processing:
      ret.emplace_back(new BattleProcessingCommand(indent, parameters));
      break;
    case EventCode::If_Win:
      ret.emplace_back(new IfWinCommand(indent));
      break;
    case EventCode::If_Escape:
      ret.emplace_back(new IfEscapeCommand(indent));
      break;
    case EventCode::If_Lose:
      ret.emplace_back(new IfLoseCommand(indent));
      break;
    case EventCode::End_del_Battle_Processing:
      ret.emplace_back(new EndBattleProcessingCommand(indent));
      break;
    case EventCode::Shop_Processing:
      parseGroup(&ShopProcessingCommand::goods, 5, 4);
      break;
    case EventCode::Name_Input_Processing:
      ret.emplace_back(new NameInputCommand(indent, parameters));
      break;
    case EventCode::Change_HP:
      ret.emplace_back(new ChangeHPCommand(indent, parameters));
      break;
    case EventCode::Change_MP:
      ret.emplace_back(new ChangeMPCommand(indent, parameters));
      break;
    case EventCode::Change_TP:
      ret.emplace_back(new ChangeTPCommand(indent, parameters));
      break;
    case EventCode::Change_EXP:
      ret.emplace_back(new ChangeEXPCommand(indent, parameters));
      break;
    case EventCode::Change_Level:
      ret.emplace_back(new ChangeLevelCommand(indent, parameters));
      break;
    case EventCode::Change_Parameter:
      ret.emplace_back(new ChangeParameterCommand(indent, parameters));
      break;
    case EventCode::Recover_All:
      ret.emplace_back(new RecoverAllCommand(indent, parameters));
      break;
    case EventCode::Change_Name:
      ret.emplace_back(new ChangeNameCommand(indent, parameters));
      break;
    case EventCode::Change_Class:
      ret.emplace_back(new ChangeClassCommand(indent, parameters));
      break;
    case EventCode::Change_State:
      ret.emplace_back(new ChangeStateCommand(indent, parameters));
      break;
    case EventCode::Change_Skill:
      ret.emplace_back(new ChangeSkillCommand(indent, parameters));
      break;
    case EventCode::Change_Equipment:
      ret.emplace_back(new ChangeEquipmentCommand(indent, parameters));
      break;
    case EventCode::Change_Profile:
      ret.emplace_back(new ChangeProfileCommand(indent, parameters));
      break;
    case EventCode::Change_Nickname:
      ret.emplace_back(new ChangeNicknameCommand(indent, parameters));
      break;
    case EventCode::Game_Over:
      ret.emplace_back(new GameOverCommand(indent));
      break;
    case EventCode::Return_To_Title_Screen:
      ret.emplace_back(new ReturnToTitleCommand(indent));
      break;
    case EventCode::Open_Menu_Screen:
      ret.emplace_back(new OpenMenuCommand(indent));
      break;
    case EventCode::Open_Save_Screen:
      ret.emplace_back(new OpenSaveCommand(indent));
      break;
    case EventCode::Abort_Battle:
      ret.emplace_back(new AbortBattleCommand(indent));
      break;
    case EventCode::Enemy_Recover_All:
      ret.emplace_back(new EnemyRecoverAllCommand(indent, parameters));
      break;
    case EventCode::Enemy_Appear:
      ret.emplace_back(new EnemyAppearCommand(indent, parameters));
      break;
    case EventCode::Enemy_Transform:
      ret.emplace_back(new EnemyTransformCommand(indent, parameters));
      break;
    case EventCode::Change_Enemy_HP:
      ret.emplace_back(new ChangeEnemyHPCommand(indent, parameters));
      break;
    case EventCode::Change_Enemy_MP:
      ret.emplace_back(new ChangeEnemyMPCommand(indent, parameters));
      break;
    case EventCode::Change_Enemy_TP:
      ret.emplace_back(new ChangeEnemyTPCommand(indent, parameters));
      break;
    case EventCode::Change_Enemy_State:
      ret.emplace_back(new ChangeEnemyStateCommand(indent, parameters));
      break;
    case EventCode::Force_Action:
      ret.emplace_back(new ForceActionCommand(indent, parameters));
      break;
    case EventCode::Show_Battle_Animation:
      ret.emplace_back(new ShowBattleAnimationCommand(indent, parameters));
      break;
    case EventCode::Change_Vehicle_Image:
      ret.emplace_back(new ChangeVehicleImageCommand(indent, parameters));
      break;
    case EventCode::Change_Actor_Images:
      ret.emplace_back(new ChangeActorImageCommand(indent, parameters));
      break;
    case EventCode::Script:
      parseGroup(&ScriptCommand::moreScript, 1);
      break;
    case EventCode::Plugin_Command_del_MV:
      ret.emplace_back(new PluginCommandMV(indent, parameters));
      break;
    case EventCode::Plugin_Command_del_MZ:
      parseGroup(&PluginCommandMZ::lines, 4);
      break;
    case EventCode::End:
      ret.emplace_back(new EndCommand(indent));
      break;
      // MovementRoute commands
    case EventCode::Move_Down:
      ret.emplace_back(new MovementMoveDownCommand(indent));
      break;
    case EventCode::Move_Left:
      ret.emplace_back(new MovementMoveLeftCommand(indent));
      break;
    case EventCode::Move_Right:
      ret.emplace_back(new MovementMoveRightCommand(indent));
      break;
    case EventCode::Move_Up:
      ret.emplace_back(new MovementMoveUpCommand(indent));
      break;
    case EventCode::Move_Lower_Left:
      ret.emplace_back(new MovementMoveLowerLeftCommand(indent));
      break;
    case EventCode::Move_Lower_Right:
      ret.emplace_back(new MovementMoveLowerRightCommand(indent));
      break;
    case EventCode::Move_Upper_Left:
      ret.emplace_back(new MovementMoveUpperLeftCommand(indent));
      break;
    case EventCode::Move_Upper_Right:
      ret.emplace_back(new MovementMoveUpperRightCommand(indent));
      break;
    case EventCode::Move_at_Random:
      ret.emplace_back(new MovementMoveAtRandomCommand(indent));
      break;
    case EventCode::Move_toward_Player:
      ret.emplace_back(new MovementMoveTowardPlayerCommand(indent));
      break;
    case EventCode::Move_away_from_Player:
      ret.emplace_back(new MovementMoveAwayFromPlayerCommand(indent));
      break;
    case EventCode::_1_Step_Forward:
      ret.emplace_back(new MovementMove1StepForwardCommand(indent));
      break;
    case EventCode::_1_Step_Backward:
      ret.emplace_back(new MovementMove1StepBackwardCommand(indent));
      break;
    case EventCode::Jump:
      ret.emplace_back(new MovementJumpCommand(indent, parameters));
      break;
    case EventCode::Wait_del_Movement:
      ret.emplace_back(new MovementWaitCommand(indent, parameters));
      break;
    case EventCode::Turn_Down:
      ret.emplace_back(new MovementTurnDownCommand(indent));
      break;
    case EventCode::Turn_Left:
      ret.emplace_back(new MovementTurnLeftCommand(indent));
      break;
    case EventCode::Turn_Right:
      ret.emplace_back(new MovementTurnRightCommand(indent));
      break;
    case EventCode::Turn_Up:
      ret.emplace_back(new MovementTurnUpCommand(indent));
      break;
    case EventCode::Turn_90_deg_Right:
      ret.emplace_back(new MovementTurn90DegRightCommand(indent));
      break;
    case EventCode::Turn_90_deg_Left:
      ret.emplace_back(new MovementTurn90DegLeftCommand(indent));
      break;
    case EventCode::Turn_180_deg:
      ret.emplace_back(new MovementTurn180DegCommand(indent));
      break;
    case EventCode::Turn_90_deg_Left_or_Right:
      ret.emplace_back(new MovementTurn90DegLeftOrRightCommand(indent));
      break;
    case EventCode::Turn_at_Random:
      ret.emplace_back(new MovementTurnAtRandomCommand(indent));
      break;
    case EventCode::Turn_toward_Player:
      ret.emplace_back(new MovementTurnTowardPlayerCommand(indent));
      break;
    case EventCode::Turn_away_from_Player:
      ret.emplace_back(new MovementTurnAwayFromPlayerCommand(indent, parameters));
      break;
    case EventCode::Switch_ON:
      ret.emplace_back(new MovementSwitchONCommand(indent, parameters));
      break;
    case EventCode::Switch_OFF:
      ret.emplace_back(new MovementSwitchOFFCommand(indent, parameters));
      break;
    case EventCode::Speed:
      ret.emplace_back(new MovementSpeedCommand(indent, parameters));
      break;
    case EventCode::Frequency:
      ret.emplace_back(new MovementFrequencyCommand(indent, parameters));
      break;
    case EventCode::Walking_Animation_ON:
      ret.emplace_back(new MovementWalkingAnimationONCommand(indent));
      break;
    case EventCode::Walking_Animation_OFF:
      ret.emplace_back(new MovementWalkingAnimationOFFCommand(indent));
      break;
    case EventCode::Stepping_Animation_ON:
      ret.emplace_back(new MovementSteppingAnimationONCommand(indent));
      break;
    case EventCode::Stepping_Animation_OFF:
      ret.emplace_back(new MovementSteppingAnimationOFFCommand(indent, parameters));
      break;
    case EventCode::Direction_Fix_ON:
      ret.emplace_back(new MovementDirectionFixONCommand(indent));
      break;
    case EventCode::Direction_Fix_OFF:
      ret.emplace_back(new MovementDirectionFixOFFCommand(indent));
      break;
    case EventCode::Through_ON:
      ret.emplace_back(new MovementThroughONCommand(indent));
      break;
    case EventCode::Through_OFF:
      ret.emplace_back(new MovementThroughOFFCommand(indent));
      break;
    case EventCode::Transparent_ON:
      ret.emplace_back(new MovementTransparentONCommand(indent));
      break;
    case EventCode::Transparent_OFF:
      ret.emplace_back(new MovementTransparentOFFCommand(indent));
      break;
    case EventCode::Change_Image:
      ret.emplace_back(new MovementChangeImageCommand(indent, parameters));
      break;
    case EventCode::Change_Opacity:
      ret.emplace_back(new MovementChangeOpacityCommand(indent, parameters));
      break;
    case EventCode::Change_Blend_Mode:
      ret.emplace_back(new MovementChangeBlendModeCommand(indent, parameters));
      break;
    case EventCode::Play_SE_del_Movement:
      ret.emplace_back(new MovementPlaySECommand(indent, parameters));
      break;
    case EventCode::Script_del_Movement: {
      ret.emplace_back(new MovementScriptCommand(indent, parameters));
      break;
    }
    default:
      UnhandledEventCommand* end = dynamic_cast<UnhandledEventCommand*>(ret.emplace_back(new UnhandledEventCommand()).get());
      end->m_indent = indent;
      end->m_code = code;
      end->data = head;
      std::cout << "Unhandled command: " << magic_enum::enum_name(code) << " (" << static_cast<int>(code) << ")" << std::endl;
      ++index;
      continue;
    }

    // Explicit widths cover grouped and compact encodings. Otherwise the typed
    // serializer owns the prefix, leaving engine and plugin additions intact.
    if (!parameterCount && !parameters.empty()) {
      known.clear();

      ret.back()->serializeParameters(known);
      parameterCount = known.size();
    }

    preserveRow(*ret.back(), head, parameterCount.value_or(0));
    ++index;
  }

  ret.clear_dirty();
  return ret;
}

namespace {
void visitAttached(const IEventCommand& parent, const auto& visit) {
  const auto child = rpgm::CommandPairs::continuation(parent.code());
  if (!child) {
    return;
  }

  const auto each = [&]<typename Parent, typename Rows>(Rows Parent::* member) {
    const auto* command = dynamic_cast<const Parent*>(&parent);
    if (!command) {
      return;
    }

    for (const auto& row : command->*member) {
      if (row) {
        visit(row);
      }
    }
  };

  switch (*child) {
  case EventCode::Next_Text:
    each(&ShowTextCommand::text);
    break;
  case EventCode::Next_Scrolling_Text:
    each(&ShowScrollTextCommand::text);
    break;
  case EventCode::Next_Comment:
    each(&CommentCommand::nextComments);
    break;
  case EventCode::Movement_Route_Step:
    each(&SetMovementRouteCommand::editNodes);
    break;
  case EventCode::Shop_Processing_Good:
    each(&ShopProcessingCommand::goods);
    break;
  case EventCode::Next_Script:
    each(&ScriptCommand::moreScript);
    break;
  case EventCode::Next_PluginMZ_Command:
    each(&PluginCommandMZ::lines);
    break;
  default:
    break;
  }
}
} // namespace

void CommandParser::visitRows(const TrackedVector<std::shared_ptr<IEventCommand>>& list, const RowVisitor& visit) {
  if (!visit) {
    return;
  }

  int step = 0;
  for (const auto& parent : list) {
    const int parentStep = step++;
    if (parent) {
      visit(parent, parentStep);
      visitAttached(*parent, [&](const auto& child) {
        visit(child, step++);
      });
    }
  }
}

void CommandParser::serialize(nlohmann::ordered_json& data, const TrackedVector<std::shared_ptr<IEventCommand>>& list, const bool movementRoute, const bool oldValues) {
  for (const auto& cmd : list) {
    if (!cmd) {
      continue;
    }

    const auto code = cmd->code();
    bool doParameters = true;
    if ((code >= EventCode::Move_Down && code <= EventCode::Script_del_Movement) || movementRoute) {
      doParameters = !rpgm::MovementParameters::forCode(code).fields.empty() || code == EventCode::Event_Dummy;
    }

    cmd->serialize(data.emplace_back(), !movementRoute || code != EventCode::Event_Dummy, doParameters, oldValues);
    visitAttached(*cmd, [&](const auto& child) {
      child->serialize(data.emplace_back(), true, true, oldValues);
    });
  }
}
