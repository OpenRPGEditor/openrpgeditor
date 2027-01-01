#pragma once

#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/MovementParameters.hpp"
#include <cstddef>
#include <cstdint>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>

namespace rpgm {
[[nodiscard]] inline std::optional<int> movementRouteTarget(const nlohmann::ordered_json& parameters) {
  constexpr int player = -1;
  if (!parameters.is_array() || parameters.size() < 2 || !parameters.at(1).is_object()) {
    return std::nullopt;
  }

  const auto target = wholeNumber(parameters.front());
  return target && *target >= player ? target : std::nullopt;
}
} // namespace rpgm

// Check the fields read by CommandParser and its command constructors before
// assigning a typed representation. Keep trailing engine/plugin extensions.
[[nodiscard]] inline bool validCommandParameters(int code, const nlohmann::ordered_json& parameters) {
  using Json = nlohmann::ordered_json;
  if (!parameters.is_array()) {
    return false;
  }

  using rpgm::fitsInt;

  enum class Field : std::uint8_t {
    Integer,
    Whole,
    Boolean,
    String,
    Object,
    Array,
    Unused
  };

  using enum Field;

  const auto has = [&](std::initializer_list<Field> fields) {
    if (parameters.size() < fields.size()) {
      return false;
    }

    size_t index = 0;
    for (const auto field : fields) {
      const auto& value = parameters[index++];
      switch (field) {
      case Integer:
        if (!fitsInt(value)) {
          return false;
        }

        break;
      case Whole:
        if (!rpgm::wholeNumber(value)) {
          return false;
        }

        break;
      case Boolean:
        if (!value.is_boolean()) {
          return false;
        }

        break;
      case String:
        if (!value.is_string()) {
          return false;
        }

        break;
      case Object:
        if (!value.is_object()) {
          return false;
        }

        break;
      case Array:
        if (!value.is_array()) {
          return false;
        }

        break;
      case Unused:
        break;
      }
    }

    return true;
  };

  const auto audio = [&](const Json& value) {
    if (!value.is_object() || !value.contains("name") || !value["name"].is_string()) {
      return false;
    }

    for (auto key : {"pan", "pitch", "volume"}) {
      if (value.contains(key) && !fitsInt(value.at(key))) {
        return false;
      }
    }

    return true;
  };

  const auto color = [&](const Json& value, size_t count) {
    return value.is_array() && value.size() >= count && std::ranges::all_of(value, fitsInt);
  };

  const auto movement = [&](const Json& step) {
    // A movement step has no event block depth. Serializing its optional indent can produce null.
    const auto operation = step.find("code");
    const auto depth = step.find("indent");
    if (operation == step.end() || !fitsInt(*operation) || (depth != step.end() && !depth->is_null() && !fitsInt(*depth))) {
      return false;
    }

    const int movementCode = operation->get<int>();
    if (movementCode < 0 || movementCode > magic_enum::enum_integer(EventCode::Script_del_Movement)) {
      return false;
    }

    const auto args = step.find("parameters");
    return validCommandParameters(movementCode, args == step.end() ? Json::array() : *args);
  };
  if (code >= magic_enum::enum_integer(EventCode::Move_Down) && code <= magic_enum::enum_integer(EventCode::Script_del_Movement)) {
    // Loading accepts values outside the editor ranges and optional audio settings.
    using Kind = rpgm::MovementParameters::Kind;
    const auto spec = rpgm::MovementParameters::forCode(magic_enum::enum_cast<EventCode>(code).value_or(EventCode::Event_Dummy));
    if (parameters.size() < spec.fields.size()) {
      return false;
    }

    std::size_t index = 0;
    for (const auto& field : spec.fields) {
      const auto& value = parameters.at(index++);
      switch (field.kind) {
      case Kind::Integer:
      case Kind::SwitchId:
        if (!fitsInt(value)) {
          return false;
        }

        break;
      case Kind::Text:
        if (!value.is_string()) {
          return false;
        }

        break;
      case Kind::Sound:
        if (!audio(value)) {
          return false;
        }

        break;
      }
    }

    return true;
  }

  switch (static_cast<EventCode>(code)) {
  case EventCode::Event_Dummy:
  case EventCode::Loop:
  case EventCode::Break_Loop:
  case EventCode::Exit_Event_Processing:
  case EventCode::Get_on_fwsl_off_Vehicle:
  case EventCode::Erase_Event:
  case EventCode::Gather_Followers:
  case EventCode::Fadeout_Screen:
  case EventCode::Fadein_Screen:
  case EventCode::Save_BGM:
  case EventCode::Resume_BGM:
  case EventCode::Stop_SE:
  case EventCode::Abort_Battle:
  case EventCode::Open_Menu_Screen:
  case EventCode::Open_Save_Screen:
  case EventCode::Game_Over:
  case EventCode::Return_To_Title_Screen:
  case EventCode::When_Cancel:
  case EventCode::End_del_ShowChoices:
  case EventCode::Else:
  case EventCode::End:
  case EventCode::Repeat_Above:
  case EventCode::If_Win:
  case EventCode::If_Escape:
  case EventCode::If_Lose:
  case EventCode::End_del_Battle_Processing:
    return true;
  case EventCode::Show_Text:
    return has({String, Integer, Integer, Integer}) && (parameters.size() < 5 || parameters[4].is_string());
  case EventCode::Show_Choices:
    if (!has({Array, Integer}) || parameters[0].empty() || !std::ranges::all_of(parameters[0], [](const Json& value) {
          return value.is_string();
        })) {
      return false;
    }

    for (size_t i = 2; i < 5 && i < parameters.size(); ++i) {
      if (!fitsInt(parameters.at(i))) {
        return false;
      }
    }

    return true;
  case EventCode::Conditional_Branch: {
    if (!has({Whole})) {
      return false;
    }

    const auto type = magic_enum::enum_cast<ConditionType>(parameters.front().get<int>());
    if (!type) {
      return false;
    }

    switch (*type) {
    case ConditionType::Switch:
    case ConditionType::Timer:
    case ConditionType::Character:
    case ConditionType::Gold:
      return has({Whole, Whole, Whole});
    case ConditionType::Variable:
      return has({Whole, Whole, Whole, Whole, Whole});
    case ConditionType::Self_Switch:
      return has({Whole, String, Whole});
    case ConditionType::Actor: {
      if (!has({Whole, Whole, Whole})) {
        return false;
      }

      const auto test = magic_enum::enum_cast<ActorConditionType>(parameters.at(2).get<int>());
      if (!test) {
        return false;
      }

      switch (*test) {
      case ActorConditionType::In_The_Party:
        return true;
      case ActorConditionType::Name:
        return has({Whole, Whole, Whole, String});
      case ActorConditionType::Class:
      case ActorConditionType::Skill:
      case ActorConditionType::Weapon:
      case ActorConditionType::Armor:
      case ActorConditionType::State:
        return has({Whole, Whole, Whole, Whole});
      default:
        return false;
      }
    }
    case ConditionType::Enemy:
      return has({Whole, Whole, Whole}) && (parameters.at(2) == magic_enum::enum_integer(EnemyConditionType::Appeared) ||
                                            (parameters.at(2) == magic_enum::enum_integer(EnemyConditionType::State) && has({Whole, Whole, Whole, Whole})));
    case ConditionType::Item:
    case ConditionType::Vehicle:
      return has({Whole, Whole});
    case ConditionType::Weapon:
    case ConditionType::Armor:
      return has({Whole, Whole, Boolean});
    case ConditionType::Button:
    case ConditionType::Script:
      return has({Whole, String});
    default:
      return false;
    }
  }
  case EventCode::Control_Variables: {
    if (!has({Whole, Whole, Whole, Whole})) {
      return false;
    }

    const auto operand = magic_enum::enum_cast<VariableControlOperand>(parameters.at(3).get<int>());
    if (!operand) {
      return false;
    }

    switch (*operand) {
    case VariableControlOperand::Constant:
    case VariableControlOperand::Variable:
      return has({Whole, Whole, Whole, Whole, Whole});
    case VariableControlOperand::Random:
      return has({Whole, Whole, Whole, Whole, Whole, Whole});
    case VariableControlOperand::Game_Data:
      return has({Whole, Whole, Whole, Whole, Whole, Whole, Whole});
    case VariableControlOperand::Script:
      return has({Whole, Whole, Whole, Whole, String});
    default:
      return false;
    }
  }
  case EventCode::Control_Timer:
    return has({Integer}) && (parameters.at(0) == magic_enum::enum_integer(TimerControl::Stop) || (parameters.at(0) == magic_enum::enum_integer(TimerControl::Start) && has({Integer, Integer})));
  case EventCode::Change_Battle_BGM:
  case EventCode::Change_Victory_ME:
  case EventCode::Change_Defeat_ME:
  case EventCode::Play_BGM:
  case EventCode::Play_BGS:
  case EventCode::Play_ME:
  case EventCode::Play_SE:
    return has({Object}) && audio(parameters[0]);
  case EventCode::Change_Vehicle_BGM:
    return has({Integer, Object}) && audio(parameters[1]);
  case EventCode::Change_Window_Color:
    return has({Array}) && color(parameters[0], 3);
  case EventCode::Set_Movement_Route: {
    if (!rpgm::movementRouteTarget(parameters)) {
      return false;
    }

    const auto& route = parameters[1];
    for (auto key : {"repeat", "skippable", "wait"}) {
      if (route.contains(key) && !route[key].is_boolean()) {
        return false;
      }
    }

    const auto list = route.find("list");
    return list != route.end() && list->is_array() && !list->empty() && std::ranges::all_of(*list, movement);
  }
  case EventCode::Movement_Route_Step:
    return !parameters.empty() && movement(parameters.front());
  case EventCode::Tint_Screen:
  case EventCode::Flash_Screen:
    return has({Array, Integer, Boolean}) && color(parameters[0], 4);
  case EventCode::Tint_Picture:
    return has({Integer, Array, Integer, Boolean}) && color(parameters[1], 4);
  case EventCode::Show_Picture:
    return has({Integer, String, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Integer});
  case EventCode::Move_Picture:
    return has({Integer, Unused, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Boolean});
  case EventCode::Set_Weather_Effect:
    return has({String, Integer, Integer, Boolean}) && (parameters[0] == "none" || parameters[0] == "rain" || parameters[0] == "storm" || parameters[0] == "snow");
  case EventCode::Change_Battle_Back:
    return has({String, String});
  case EventCode::Change_Parallax:
    return has({String, Boolean, Boolean, Integer, Integer});
  case EventCode::Battle_Processing:
    return has({Integer, Integer, Boolean, Boolean});
  case EventCode::Change_Actor_Images:
    return has({Integer, String, Integer, String, Integer, String});
  case EventCode::Change_Vehicle_Image:
    return has({Integer, String, Integer});
  case EventCode::Plugin_Command_del_MZ:
    return has({String, String, String, Object});
  case EventCode::Show_Scrolling_Text:
    return has({Integer, Boolean});
  case EventCode::Comment:
  case EventCode::Label:
  case EventCode::Jump_To_Label:
  case EventCode::Play_Movie:
  case EventCode::Script:
  case EventCode::Plugin_Command_del_MV:
  case EventCode::Next_Text:
  case EventCode::Next_Scrolling_Text:
  case EventCode::Next_Comment:
  case EventCode::Next_Script:
  case EventCode::Next_PluginMZ_Command:
    return has({String});
  case EventCode::Control_Self_Switch:
    return has({String, Integer});
  case EventCode::Change_Name:
  case EventCode::Change_Nickname:
  case EventCode::Change_Profile:
  case EventCode::When_Selected:
    return has({Integer, String});
  case EventCode::Common_Event:
  case EventCode::Change_Save_Access:
  case EventCode::Change_Menu_Access:
  case EventCode::Change_Encounter:
  case EventCode::Change_Formation_Access:
  case EventCode::Change_Transparency:
  case EventCode::Change_Player_Followers:
  case EventCode::Wait:
  case EventCode::Erase_Picture:
  case EventCode::Fadeout_BGM:
  case EventCode::Fadeout_BGS:
  case EventCode::Change_Map_Display_Name:
  case EventCode::Change_Tileset:
  case EventCode::Enemy_Recover_All:
  case EventCode::Enemy_Appear:
    return has({Integer});
  case EventCode::Select_Item:
    return has({Integer}) && (parameters.size() == 1 || fitsInt(parameters.at(1)));
  case EventCode::Input_Number:
  case EventCode::Rotate_Picture:
  case EventCode::Name_Input_Processing:
  case EventCode::Recover_All:
  case EventCode::Enemy_Transform:
    return has({Integer, Integer});
  case EventCode::Show_Animation:
  case EventCode::Show_Balloon_Icon:
    return has({Whole, Whole, Boolean});
  case EventCode::Change_Party_Member:
  case EventCode::Change_Class:
  case EventCode::Show_Battle_Animation:
    return has({Integer, Integer, Boolean});
  case EventCode::Control_Switches:
    return has({Whole, Whole, Whole});
  case EventCode::Change_Gold:
  case EventCode::Scroll_Map:
  case EventCode::Change_Equipment:
  case EventCode::Change_Enemy_State:
    return has({Integer, Integer, Integer});
  case EventCode::Shake_Screen:
    return has({Integer, Integer, Integer, Boolean});
  case EventCode::Change_Items:
  case EventCode::Change_State:
  case EventCode::Change_Skill:
  case EventCode::Change_Enemy_MP:
  case EventCode::Force_Action:
  case EventCode::Change_Enemy_TP:
  case EventCode::Shop_Processing_Good:
    return has({Integer, Integer, Integer, Integer});
  case EventCode::Change_Weapons:
  case EventCode::Change_Armors:
  case EventCode::Shop_Processing:
  case EventCode::Change_Enemy_HP:
    return has({Integer, Integer, Integer, Integer, Boolean});
  case EventCode::Get_Location_Info:
    return has({Whole, Whole, Whole, Whole}) && (parameters.at(2) == magic_enum::enum_integer(LocationSource::Character) || (parameters.size() >= 5 && rpgm::wholeNumber(parameters.at(4))));
  case EventCode::Set_Event_Location:
    if (!has({Whole, Whole, Whole}) || (parameters.size() > 4 && !rpgm::wholeNumber(parameters.at(4)))) {
      return false;
    }

    if (parameters.at(1) == magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event)) {
      return parameters.size() == 3 || parameters.at(3).is_null() || rpgm::wholeNumber(parameters.at(3));
    }

    return parameters.size() >= 4 && rpgm::wholeNumber(parameters.at(3)) &&
           (parameters.size() >= 5 || parameters.at(1) == magic_enum::enum_integer(TransferMode::Direct) || parameters.at(1) == magic_enum::enum_integer(TransferMode::Variable_Designation));
  case EventCode::Set_Vehicle_Location:
    return has({Whole, Whole, Whole, Whole, Whole});
  case EventCode::Change_MP:
  case EventCode::Change_TP:
    return has({Integer, Integer, Integer, Integer, Integer});
  case EventCode::Change_HP:
  case EventCode::Change_EXP:
  case EventCode::Change_Level:
    return has({Integer, Integer, Integer, Integer, Integer, Boolean});
  case EventCode::Transfer_Player:
    return has({Whole, Whole, Whole, Whole}) && (parameters.size() < 5 || rpgm::wholeNumber(parameters.at(4))) && (parameters.size() < 6 || rpgm::wholeNumber(parameters.at(5)));
  case EventCode::Change_Parameter:
    return has({Integer, Integer, Integer, Integer, Integer, Integer});
  default:
    return false;
  }
}
