#ifndef ORE_EDITOR_MAP_COMMANDS_COMMAND_THEME_HPP
#define ORE_EDITOR_MAP_COMMANDS_COMMAND_THEME_HPP

#include "Database/EventCode.hpp"

#include "glacier/widgets/core/Widget.hpp"

namespace editor {
// Resolve librpgm's semantic tags through the same cascade as the command
// table. CommandFlow targets the family, CommandConditionalBranch targets one operation.
// Metadata keeps its independent color even under an operation override.
class CommandTheme {
public:
  // Use the stored identifier so translations cannot change a selector.
  static std::string operation(int code);

  static std::optional<glacier::Color> resolve(const glacier::Widget& view, const glacier::Theme& theme, std::string_view operation, int code, std::optional<std::uint32_t> rgb) {
    if (!rgb) {
      return {};
    }

    auto ink = glacier::Color::fromHex(*rgb);
    for (const auto& entry : PALETTE) {
      if (entry.original != *rgb) {
        continue;
      }

      const auto command = static_cast<EventCode>(code);
      const bool script = *rgb == 0x8d66c6 && (command == EventCode::Script || command == EventCode::Next_Script || command == EventCode::Plugin_Command_del_MV ||
                                               command == EventCode::Plugin_Command_del_MZ || command == EventCode::Next_PluginMZ_Command);
      const auto color = glacier::Color::fromHex(script ? 0xd7a4ef : entry.ink);
      ink = view.styled(theme, script ? "CommandScripts" : entry.name, {.foreground = color}).foreground;
      break;
    }

    if (*rgb == 0x808080 || *rgb == 0xffffff || *rgb == 0xffff00) {
      return ink;
    }

    return view.styled(theme, operation, {.foreground = ink}).foreground;
  }

private:
  struct Entry {
    const char* name;
    std::uint32_t original;
    std::uint32_t ink;
  };

  static constexpr Entry PALETTE[]{
      {"CommandDialogue", 0x8d66c6, 0xc9a3ff}, {"CommandComments", 0x008000, 0x86d59c}, {"CommandFlow", 0x268bd2, 0x72c7ff},     {"CommandVariables", 0xcb6a6a, 0xff8d88},
      {"CommandParty", 0xff8c00, 0xffb865},    {"CommandSystem", 0xd33682, 0xf58dca},   {"CommandMovement", 0xc87a7a, 0xf8aa98}, {"CommandScreen", 0x808000, 0xd3d779},
      {"CommandWait", 0xdc143c, 0xff7996},     {"CommandPictures", 0x817dff, 0xada6ff}, {"CommandAudio", 0x008080, 0x5cdbce},    {"CommandMap", 0xff1493, 0xff89bd},
      {"CommandScenes", 0x1e90ff, 0x81afff},   {"CommandBattle", 0x6c71c4, 0xb3b4ff},   {"CommandDetails", 0x808080, 0xb2bbc8},  {"CommandEmphasis", 0xffff00, 0xffda75},
      {"CommandPlain", 0xffffff, 0xdee5ed},
  };
};
} // namespace editor

#endif
