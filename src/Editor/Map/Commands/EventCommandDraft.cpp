#include "Editor/Map/Commands/EventCommandDraft.hpp"
#include "Database/EventCode.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <limits>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
const Json DEFAULT_AUDIO = {{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}};

struct Command {
  EventCode code;
  const char* name;
  Json defaults;
};

// Only the parameters change when switching types. The owning event list
// manages indentation and the continuation records of multiline commands.
const std::vector<Command> COMMANDS{
    {.code = EventCode::Change_Weapons, .name = trNoop("Change Weapons"), .defaults = {1, 0, 0, 1, false}},
    {.code = EventCode::Change_Armors, .name = trNoop("Change Armors"), .defaults = {1, 0, 0, 1, false}},
    {.code = EventCode::Change_Party_Member, .name = trNoop("Change Party Member"), .defaults = {1, 0, false}},
    {.code = EventCode::Change_Save_Access, .name = trNoop("Change Save Access"), .defaults = {0}},
    {.code = EventCode::Change_Menu_Access, .name = trNoop("Change Menu Access"), .defaults = {0}},
    {.code = EventCode::Change_Encounter, .name = trNoop("Change Encounter"), .defaults = {0}},
    {.code = EventCode::Change_Formation_Access, .name = trNoop("Change Formation Access"), .defaults = {0}},
    {.code = EventCode::Change_Window_Color, .name = trNoop("Change Window Color"), .defaults = Json::array({Json::array({0, 0, 0})})},
    {.code = EventCode::Set_Vehicle_Location, .name = trNoop("Set Vehicle Location"), .defaults = {0, 0, 1, 0, 0}},
    {.code = EventCode::Set_Event_Location, .name = trNoop("Set Event Location"), .defaults = {0, 0, 0, 0, 0}},
    {.code = EventCode::Scroll_Map, .name = trNoop("Scroll Map"), .defaults = {2, 1, 4}},
    {.code = EventCode::Get_on_fwsl_off_Vehicle, .name = trNoop("Get on/off Vehicle"), .defaults = Json::array()},
    {.code = EventCode::Change_Transparency, .name = trNoop("Change Transparency"), .defaults = {0}},
    {.code = EventCode::Show_Animation, .name = trNoop("Show Animation"), .defaults = {0, 1, false}},
    {.code = EventCode::Show_Balloon_Icon, .name = trNoop("Show Balloon Icon"), .defaults = {0, 1, false}},
    {.code = EventCode::Change_Player_Followers, .name = trNoop("Change Player Followers"), .defaults = {0}},
    {.code = EventCode::Gather_Followers, .name = trNoop("Gather Followers"), .defaults = Json::array()},
    {.code = EventCode::Tint_Screen, .name = trNoop("Tint Screen"), .defaults = {{0, 0, 0, 0}, 60, true}},
    {.code = EventCode::Flash_Screen, .name = trNoop("Flash Screen"), .defaults = {{255, 255, 255, 170}, 60, true}},
    {.code = EventCode::Shake_Screen, .name = trNoop("Shake Screen"), .defaults = {5, 5, 60, true}},
    {.code = EventCode::Show_Picture, .name = trNoop("Show Picture"), .defaults = {1, "", 0, 0, 0, 0, 100, 100, 255, 0}},
    {.code = EventCode::Move_Picture, .name = trNoop("Move Picture"), .defaults = {1, 0, 0, 0, 0, 0, 100, 100, 255, 0, 60, true}},
    {.code = EventCode::Rotate_Picture, .name = trNoop("Rotate Picture"), .defaults = {1, 0}},
    {.code = EventCode::Tint_Picture, .name = trNoop("Tint Picture"), .defaults = {1, {0, 0, 0, 0}, 60, true}},
    {.code = EventCode::Erase_Picture, .name = trNoop("Erase Picture"), .defaults = {1}},
    {.code = EventCode::Set_Weather_Effect, .name = trNoop("Set Weather Effect"), .defaults = {"none", 5, 60, true}},
    {.code = EventCode::Play_Movie, .name = trNoop("Play Movie"), .defaults = {""}},
    {.code = EventCode::Change_Map_Display_Name, .name = trNoop("Change Map Display Name"), .defaults = {0}},
    {.code = EventCode::Change_Tileset, .name = trNoop("Change Tileset"), .defaults = {1}},
    {.code = EventCode::Change_Battle_Back, .name = trNoop("Change Battle Back"), .defaults = {"", ""}},
    {.code = EventCode::Change_Parallax, .name = trNoop("Change Parallax"), .defaults = {"", false, false, 0, 0}},
    {.code = EventCode::Shop_Processing, .name = trNoop("Shop Processing"), .defaults = {0, 1, 0, 0, false}},
    {.code = EventCode::Name_Input_Processing, .name = trNoop("Name Input Processing"), .defaults = {1, 8}},
    {.code = EventCode::Change_HP, .name = trNoop("Change HP"), .defaults = {0, 1, 0, 0, 1, false}},
    {.code = EventCode::Change_MP, .name = trNoop("Change MP"), .defaults = {0, 1, 0, 0, 1}},
    {.code = EventCode::Change_State, .name = trNoop("Change State"), .defaults = {0, 1, 0, 1}},
    {.code = EventCode::Recover_All, .name = trNoop("Recover All"), .defaults = {0, 1}},
    {.code = EventCode::Change_EXP, .name = trNoop("Change EXP"), .defaults = {0, 1, 0, 0, 1, false}},
    {.code = EventCode::Change_Level, .name = trNoop("Change Level"), .defaults = {0, 1, 0, 0, 1, false}},
    {.code = EventCode::Change_Parameter, .name = trNoop("Change Parameter"), .defaults = {0, 1, 0, 0, 0, 1}},
    {.code = EventCode::Change_Skill, .name = trNoop("Change Skill"), .defaults = {0, 1, 0, 1}},
    {.code = EventCode::Change_Equipment, .name = trNoop("Change Equipment"), .defaults = {1, 1, 0}},
    {.code = EventCode::Change_Name, .name = trNoop("Change Name"), .defaults = {1, ""}},
    {.code = EventCode::Change_Class, .name = trNoop("Change Class"), .defaults = {1, 1, false}},
    {.code = EventCode::Change_Actor_Images, .name = trNoop("Change Actor Images"), .defaults = {1, "", 0, "", 0, ""}},
    {.code = EventCode::Change_Vehicle_Image, .name = trNoop("Change Vehicle Image"), .defaults = {0, "", 0}},
    {.code = EventCode::Change_Nickname, .name = trNoop("Change Nickname"), .defaults = {1, ""}},
    {.code = EventCode::Change_Profile, .name = trNoop("Change Profile"), .defaults = {1, ""}},
    {.code = EventCode::Change_TP, .name = trNoop("Change TP"), .defaults = {0, 1, 0, 0, 1}},
    {.code = EventCode::Change_Enemy_HP, .name = trNoop("Change Enemy HP"), .defaults = {0, 0, 0, 1, false}},
    {.code = EventCode::Change_Enemy_MP, .name = trNoop("Change Enemy MP"), .defaults = {0, 0, 0, 1}},
    {.code = EventCode::Change_Enemy_State, .name = trNoop("Change Enemy State"), .defaults = {0, 0, 1}},
    {.code = EventCode::Enemy_Recover_All, .name = trNoop("Enemy Recover All"), .defaults = {0}},
    {.code = EventCode::Enemy_Appear, .name = trNoop("Enemy Appear"), .defaults = {0}},
    {.code = EventCode::Enemy_Transform, .name = trNoop("Enemy Transform"), .defaults = {0, 1}},
    {.code = EventCode::Show_Battle_Animation, .name = trNoop("Show Battle Animation"), .defaults = {0, 1, false}},
    {.code = EventCode::Abort_Battle, .name = trNoop("Abort Battle"), .defaults = Json::array()},
    {.code = EventCode::Change_Enemy_TP, .name = trNoop("Change Enemy TP"), .defaults = {0, 0, 0, 1}},
    {.code = EventCode::Show_Text, .name = trNoop("Show Text"), .defaults = {"", 0, 0, 2}},
    {.code = EventCode::Next_Text, .name = trNoop("Text"), .defaults = {""}},
    {.code = EventCode::Show_Choices, .name = trNoop("Show Choices"), .defaults = {{"Yes", "No"}, 1, 0, 2, 0}},
    {.code = EventCode::Input_Number, .name = trNoop("Input Number"), .defaults = {1, 1}},
    {.code = EventCode::Select_Item, .name = trNoop("Select Item"), .defaults = {1, 2}},
    {.code = EventCode::Show_Scrolling_Text, .name = trNoop("Show Scrolling Text"), .defaults = {2, false}},
    {.code = EventCode::Next_Scrolling_Text, .name = trNoop("Scrolling Text"), .defaults = {""}},
    {.code = EventCode::Comment, .name = trNoop("Comment"), .defaults = {""}},
    {.code = EventCode::Conditional_Branch, .name = trNoop("Conditional Branch"), .defaults = {0, 1, 0}},
    {.code = EventCode::Loop, .name = trNoop("Loop"), .defaults = Json::array()},
    {.code = EventCode::Break_Loop, .name = trNoop("Break Loop"), .defaults = Json::array()},
    {.code = EventCode::Exit_Event_Processing, .name = trNoop("Exit Event Processing"), .defaults = Json::array()},
    {.code = EventCode::Common_Event, .name = trNoop("Common Event"), .defaults = {1}},
    {.code = EventCode::Label, .name = trNoop("Label"), .defaults = {""}},
    {.code = EventCode::Jump_To_Label, .name = trNoop("Jump to Label"), .defaults = {""}},
    {.code = EventCode::Control_Switches, .name = trNoop("Control Switches"), .defaults = {1, 1, 0}},
    {.code = EventCode::Control_Variables, .name = trNoop("Control Variables"), .defaults = {1, 1, 0, 0, 0}},
    {.code = EventCode::Control_Self_Switch, .name = trNoop("Control Self Switch"), .defaults = {"A", 0}},
    {.code = EventCode::Control_Timer, .name = trNoop("Control Timer"), .defaults = {0, 0}},
    {.code = EventCode::Change_Gold, .name = trNoop("Change Gold"), .defaults = {0, 0, 0}},
    {.code = EventCode::Change_Items, .name = trNoop("Change Items"), .defaults = {1, 0, 0, 1}},
    {.code = EventCode::Change_Battle_BGM, .name = trNoop("Change Battle BGM"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Change_Victory_ME, .name = trNoop("Change Victory ME"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Change_Defeat_ME, .name = trNoop("Change Defeat ME"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Change_Vehicle_BGM, .name = trNoop("Change Vehicle BGM"), .defaults = Json::array({0, DEFAULT_AUDIO})},
    {.code = EventCode::Transfer_Player, .name = trNoop("Transfer Player"), .defaults = {0, 1, 0, 0, 0, 0}},
    {
        .code = EventCode::Set_Movement_Route,
        .name = trNoop("Set Movement Route"),
        .defaults = Json::array({-1, {{"list", Json::array({{{"code", 0}, {"parameters", Json::array()}}})}, {"repeat", false}, {"skippable", false}, {"wait", true}}}),
    },
    {.code = EventCode::Erase_Event, .name = trNoop("Erase Event"), .defaults = Json::array()},
    {.code = EventCode::Fadeout_Screen, .name = trNoop("Fadeout Screen"), .defaults = Json::array()},
    {.code = EventCode::Fadein_Screen, .name = trNoop("Fadein Screen"), .defaults = Json::array()},
    {.code = EventCode::Wait, .name = trNoop("Wait"), .defaults = {60}},
    {.code = EventCode::Play_BGM, .name = trNoop("Play BGM"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Fadeout_BGM, .name = trNoop("Fadeout BGM"), .defaults = {10}},
    {.code = EventCode::Save_BGM, .name = trNoop("Save BGM"), .defaults = Json::array()},
    {.code = EventCode::Resume_BGM, .name = trNoop("Resume BGM"), .defaults = Json::array()},
    {.code = EventCode::Play_BGS, .name = trNoop("Play BGS"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Fadeout_BGS, .name = trNoop("Fadeout BGS"), .defaults = {10}},
    {.code = EventCode::Play_ME, .name = trNoop("Play ME"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Play_SE, .name = trNoop("Play SE"), .defaults = Json::array({DEFAULT_AUDIO})},
    {.code = EventCode::Stop_SE, .name = trNoop("Stop SE"), .defaults = Json::array()},
    {.code = EventCode::Battle_Processing, .name = trNoop("Battle Processing"), .defaults = {0, 1, false, false}},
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

} // namespace

std::string EventCommandDraft::caption(int code) {
  if (const auto* command = definition(code); command != nullptr) {
    return glacier::tr(command->name);
  }

  if (code == std::to_underlying(EventCode::Next_Comment)) {
    return glacier::tr("Comment");
  }

  if (code == std::to_underlying(EventCode::Next_Script)) {
    return glacier::tr("Script");
  }

  return glacier::trFormat("Command {}", code);
}

bool EventCommandDraft::hasSettings(int code) {
  const auto* item = definition(code);
  return item != nullptr && !item->defaults.empty();
}

bool EventCommandDraft::immediate(int code) {
  const auto* item = definition(code);
  return item != nullptr && item->defaults.empty();
}

bool EventCommandDraft::modified() const {
  return m_record.get() != m_original;
}

void EventCommandDraft::open(const Json& record) {
  m_drafts.clear();
  auto& current = m_record.get();
  current = record.is_object() ? record : Json::object();
  m_original = current;
  const auto code = current.find("code");
  m_picking = code == current.end() || *code == 0;
  m_code = code != current.end() && code->is_number_integer() && *code > 0 && *code <= std::numeric_limits<int>::max() ? code->get<int>() : -1;
  if (m_picking && !current.contains("indent")) {
    current.emplace("indent", 0);
  }
}

bool EventCommandDraft::select(int code, bool mz) {
  const auto* item = definition(code);
  if (item == nullptr || (!m_picking && m_code == code)) {
    return false;
  }

  auto& current = m_record.get();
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

  Json parameters = item->defaults;
  if (item->code == EventCode::Show_Choices) {
    parameters.at(0) = Json::array({glacier::tr("Yes"), glacier::tr("No")});
  } else if (mz && item->code == EventCode::Show_Text) {
    parameters.push_back("");
  } else if (mz && item->code == EventCode::Move_Picture) {
    parameters.push_back(0);
  } else if (mz && item->code == EventCode::Scroll_Map) {
    parameters.push_back(false);
  }

  current.update(Json{{"code", code}, {"parameters", std::move(parameters)}});
  return true;
}
} // namespace editor
