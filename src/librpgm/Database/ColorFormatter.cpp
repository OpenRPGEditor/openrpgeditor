#include "Database/ColorFormatter.hpp"

#include "Database/EventCode.hpp"
#include <charconv>
#include <map>

#include <string_view>

using std::string_view_literals::operator""sv;

// clang-format off
namespace solarized {
constexpr auto INDIGO  = "&push-color=#8d66c6;"sv;
constexpr auto BLUE    = "&push-color=#268BD2;"sv;
constexpr auto RED     = "&push-color=#cb6a6a;"sv;
constexpr auto YELLOW  = "&push-color=#B58900;"sv;
constexpr auto ORANGE  = "&push-color=#CB4B16;"sv;
constexpr auto MAGENTA = "&push-color=#D33682;"sv;
constexpr auto CYAN    = "&push-color=#2AA198;"sv;
constexpr auto VIOLET  = "&push-color=#6C71C4;"sv;
constexpr auto BASE00  = "&push-color=#657B83;"sv;
constexpr auto BASE01  = "&push-color=#586E75;"sv;
constexpr auto BASE02  = "&push-color=#073642;"sv;
constexpr auto BASE03  = "&push-color=#000236;"sv;
constexpr auto BASE0   = "&push-color=#839496;"sv;
constexpr auto BASE1   = "&push-color=#96A1A1;"sv;
constexpr auto BASE2   = "&push-color=#EEE8D5;"sv;
constexpr auto BASE3   = "&push-color=#FDF6E3;"sv;
constexpr auto PURPLE  = "&push-color=#817DFF;"sv;
constexpr auto MAROON  = "&push-color=#c87a7a;"sv;
}
namespace raw {
constexpr auto INDIGO      = "&push-color=#4b0082;"sv;
constexpr auto BLUE        = "&push-color=#0000ff;"sv;
constexpr auto RED         = "&push-color=#ff0000;"sv;
constexpr auto DARK_ORANGE  = "&push-color=#ff8c00;"sv;
constexpr auto MAGENTA     = "&push-color=#ff00ff;"sv;
constexpr auto MAROON      = "&push-color=#800000;"sv;
constexpr auto OLIVE       = "&push-color=#808000;"sv;
constexpr auto CRIMSON     = "&push-color=#dc143c;"sv;
constexpr auto PURPLE      = "&push-color=#800080;"sv;
constexpr auto TEAL        = "&push-color=#008080;"sv;
constexpr auto DEEP_PINK    = "&push-color=#ff1493;"sv;
constexpr auto DODGER_BLUE  = "&push-color=#1e90ff;"sv;
constexpr auto DARK_VIOLET  = "&push-color=#9400d3;"sv;
constexpr auto GRAY        = "&push-color=#808080;"sv;
constexpr auto GREEN       = "&push-color=#008000;"sv;
constexpr auto WHITE       = "&push-color=#FFFFFF;"sv;
}
// clang-format on

static const std::map<EventCode, std::string_view> COMMAND_COLORS{
    // clang-format off
  {EventCode::Event_Dummy,              raw::WHITE},
  {EventCode::Show_Text,                solarized::INDIGO},
  {EventCode::Next_Text,                solarized::INDIGO},
  {EventCode::Show_Choices,             solarized::INDIGO},
  {EventCode::Input_Number,             solarized::INDIGO},
  {EventCode::When_Selected,            solarized::INDIGO},
  {EventCode::When_Cancel,              solarized::INDIGO},
  {EventCode::End_del_ShowChoices,      solarized::INDIGO},
  {EventCode::Select_Item,              solarized::INDIGO},
  {EventCode::Show_Scrolling_Text,      solarized::INDIGO},
  {EventCode::Next_Scrolling_Text,      solarized::INDIGO},
  {EventCode::Comment,                  raw::GREEN},
  {EventCode::Next_Comment,             raw::GREEN},
  {EventCode::Conditional_Branch,       solarized::BLUE},
  {EventCode::Else,                     solarized::BLUE},
  {EventCode::End,                      solarized::BLUE},
  {EventCode::Loop,                     solarized::BLUE},
  {EventCode::Repeat_Above,             solarized::BLUE},
  {EventCode::Break_Loop,               solarized::BLUE},
  /*{EventCode::Continue_Loop,            solarized::blue}, Unused */
  {EventCode::Exit_Event_Processing,    solarized::BLUE},
  {EventCode::Common_Event,             solarized::BLUE},
  {EventCode::Label,                    solarized::BLUE},
  {EventCode::Jump_To_Label,            solarized::BLUE},
  {EventCode::Control_Switches,         solarized::RED},
  {EventCode::Control_Variables,        solarized::RED},
  {EventCode::Control_Self_Switch,      solarized::RED},
  {EventCode::Control_Timer,            solarized::RED},
  {EventCode::Change_Gold,              raw::DARK_ORANGE},
  {EventCode::Change_Items,             raw::DARK_ORANGE},
  {EventCode::Change_Weapons,           raw::DARK_ORANGE},
  {EventCode::Change_Armors,            raw::DARK_ORANGE},
  {EventCode::Change_Party_Member,      raw::DARK_ORANGE},
  {EventCode::Change_Battle_BGM,        solarized::MAGENTA},
  {EventCode::Change_Victory_ME,        solarized::MAGENTA},
  {EventCode::Change_Save_Access,       solarized::MAGENTA},
  {EventCode::Change_Menu_Access,       solarized::MAGENTA},
  {EventCode::Change_Encounter, solarized::MAGENTA},
  {EventCode::Change_Formation_Access,  solarized::MAGENTA},
  {EventCode::Change_Window_Color,      solarized::MAGENTA},
  {EventCode::Change_Defeat_ME,         solarized::MAGENTA},
  {EventCode::Change_Vehicle_BGM,      solarized::MAGENTA},
  {EventCode::Transfer_Player,          solarized::MAROON},
  {EventCode::Set_Vehicle_Location,     solarized::MAROON},
  {EventCode::Set_Event_Location,       solarized::MAROON},
  {EventCode::Scroll_Map,               solarized::MAROON},
  {EventCode::Set_Movement_Route,       solarized::MAROON},
  {EventCode::Movement_Route_Step,      solarized::MAROON},
  {EventCode::Get_on_fwsl_off_Vehicle,  solarized::MAROON},
  {EventCode::Change_Transparency,      solarized::MAROON},
  {EventCode::Change_Player_Followers,  solarized::MAROON},
  {EventCode::Gather_Followers,         solarized::MAROON},
  {EventCode::Show_Animation,           solarized::MAROON},
  {EventCode::Show_Balloon_Icon,        solarized::MAROON},
  {EventCode::Erase_Event,              solarized::MAROON},
  {EventCode::Fadeout_Screen,           raw::OLIVE},
  {EventCode::Fadein_Screen,            raw::OLIVE},
  {EventCode::Tint_Screen,              raw::OLIVE},
  {EventCode::Flash_Screen,             raw::OLIVE},
  {EventCode::Shake_Screen,             raw::OLIVE},
  {EventCode::Wait,                     raw::CRIMSON},
  {EventCode::Show_Picture,             solarized::PURPLE},
  {EventCode::Move_Picture,             solarized::PURPLE},
  {EventCode::Rotate_Picture,           solarized::PURPLE},
  {EventCode::Tint_Picture,             solarized::PURPLE},
  {EventCode::Erase_Picture,            solarized::PURPLE},
  {EventCode::Set_Weather_Effect,       raw::OLIVE},
  {EventCode::Play_BGM,                 raw::TEAL},
  {EventCode::Fadeout_BGM,              raw::TEAL},
  {EventCode::Save_BGM,                 raw::TEAL},
  {EventCode::Resume_BGM,               raw::TEAL},
  {EventCode::Play_BGS,                 raw::TEAL},
  {EventCode::Fadeout_BGS,              raw::TEAL},
  {EventCode::Play_ME,                  raw::TEAL},
  {EventCode::Play_SE,                  raw::TEAL},
  {EventCode::Stop_SE,                  raw::TEAL},
  {EventCode::Play_Movie,               raw::TEAL},
  {EventCode::Change_Map_Display_Name,  raw::DEEP_PINK},
  {EventCode::Change_Tileset,           raw::DEEP_PINK},
  {EventCode::Change_Battle_Back,       raw::DEEP_PINK},
  {EventCode::Change_Parallax,          raw::DEEP_PINK},
  {EventCode::Get_Location_Info,        raw::DEEP_PINK},
  {EventCode::Battle_Processing,        raw::DODGER_BLUE},
  {EventCode::If_Win,                   raw::DODGER_BLUE},
  {EventCode::If_Escape,                raw::DODGER_BLUE},
  {EventCode::If_Lose,                  raw::DODGER_BLUE},
  {EventCode::End_del_Battle_Processing,raw::DODGER_BLUE},
  {EventCode::Shop_Processing,          raw::DODGER_BLUE},
  {EventCode::Shop_Processing_Good,     raw::DODGER_BLUE},
  {EventCode::Name_Input_Processing,    raw::DODGER_BLUE},
  {EventCode::Change_HP,                raw::DARK_ORANGE},
  {EventCode::Change_MP,                raw::DARK_ORANGE},
  {EventCode::Change_TP,                raw::DARK_ORANGE},
  {EventCode::Change_State,             raw::DARK_ORANGE},
  {EventCode::Recover_All,              raw::DARK_ORANGE},
  {EventCode::Change_EXP,               raw::DARK_ORANGE},
  {EventCode::Change_Level,             raw::DARK_ORANGE},
  {EventCode::Change_Parameter,         raw::DARK_ORANGE},
  {EventCode::Change_Skill,             raw::DARK_ORANGE},
  {EventCode::Change_Equipment,         raw::DARK_ORANGE},
  {EventCode::Change_Name,              raw::DARK_ORANGE},
  {EventCode::Change_Class,             raw::DARK_ORANGE},
  {EventCode::Change_Actor_Images,      solarized::MAGENTA},
  {EventCode::Change_Vehicle_Image,     solarized::MAGENTA},
  {EventCode::Change_Nickname,          raw::DARK_ORANGE},
  {EventCode::Change_Profile,           raw::DARK_ORANGE},
  {EventCode::Change_Enemy_HP,          solarized::VIOLET},
  {EventCode::Change_Enemy_MP,          solarized::VIOLET},
  {EventCode::Change_Enemy_TP,          solarized::VIOLET},
  {EventCode::Change_Enemy_State,       solarized::VIOLET},
  {EventCode::Enemy_Recover_All,        solarized::VIOLET},
  {EventCode::Enemy_Appear,             solarized::VIOLET},
  {EventCode::Enemy_Transform,          solarized::VIOLET},
  {EventCode::Show_Battle_Animation,    solarized::VIOLET},
  {EventCode::Force_Action,             solarized::VIOLET},
  {EventCode::Abort_Battle,             solarized::VIOLET},
  {EventCode::Open_Menu_Screen,         raw::DODGER_BLUE},
  {EventCode::Open_Save_Screen,         raw::DODGER_BLUE},
  {EventCode::Return_To_Title_Screen,   raw::DODGER_BLUE},
  {EventCode::Game_Over,                raw::DODGER_BLUE},
  {EventCode::Script,                   solarized::INDIGO},
  {EventCode::Next_Script,              solarized::INDIGO},
  {EventCode::Plugin_Command_del_MV,         solarized::INDIGO},
  {EventCode::Plugin_Command_del_MZ,         solarized::INDIGO},
  {EventCode::Next_PluginMZ_Command,    solarized::INDIGO},
    // clang-format on
};

std::string ColorFormatter::getColorCode(EventCode command, bool color) {
  if (!color) {
    return {};
  }

  auto found = COMMAND_COLORS.find(command);
  return std::string(found == COMMAND_COLORS.end() ? raw::GRAY : found->second);
}

std::string ColorFormatter::popColor(bool color) {
  return color ? "&pop-color;" : "";
}

std::vector<ColorFormatter::Run> ColorFormatter::runs(std::string_view text) {
  constexpr std::string_view push = "&push-color=#";
  constexpr std::string_view pop = "&pop-color;";
  std::vector<Run> result;
  std::vector<std::uint32_t> stack;
  size_t start = 0;
  auto flush = [&](size_t end) {
    if (end > start) {
      result.push_back({std::string(text.substr(start, end - start)), stack.empty() ? std::nullopt : std::optional(stack.back())});
    }
  };

  for (size_t pos = 0; pos < text.size();) {
    const auto rest = text.substr(pos);
    if (rest.starts_with(pop) && !stack.empty()) {
      flush(pos);
      stack.pop_back();
      pos += pop.size();
      start = pos;
    } else if (rest.starts_with(push) && rest.size() >= push.size() + 7 && rest[push.size() + 6] == ';') {
      const char* hex = rest.data() + push.size();
      std::uint32_t rgb{};
      const auto [end, error] = std::from_chars(hex, hex + 6, rgb, 16);
      if (error != std::errc{} || end != hex + 6) {
        ++pos;
        continue;
      }

      flush(pos);
      stack.push_back(rgb);
      pos += push.size() + 7;
      start = pos;
    } else {
      ++pos;
    }
  }

  flush(text.size());
  return result;
}

std::string ColorFormatter::getColor(FormatColor preset, bool color) {
  if (!color) {
    return {};
  }

  switch (preset) {
  case FormatColor::Gray:
    return raw::GRAY.data();
  case FormatColor::Red:
    return solarized::RED.data();
  case FormatColor::Default:
  default:
    return "&push-color=#FFFF00;";
  }
}
