#pragma once

#include "glacier/core/Settings.hpp"
#include "glacier/core/Types.hpp"
#include <charconv>
#include <optional>
#include <vector>

namespace editor {
// Keep librpgm's color tags intact. Only the editor maps their RGB values to
// the active command palette, including nested runs such as face metadata.
class CommandTheme {
public:
  explicit CommandTheme(const glacier::Settings& settings = {})
  : m_settings(settings)
  , m_script(parse(settings.value("scripts")).value_or(0xd7a4ef)) {
    for (auto& entry : m_palette) {
      if (auto color = parse(settings.value(entry.name)))
        entry.ink = *color;
    }
  }

  [[nodiscard]] std::optional<glacier::Color> resolve(int code, std::optional<std::uint32_t> rgb) const {
    if (!rgb)
      return {};
    if (*rgb != 0x808080 && *rgb != 0xffffff && *rgb != 0xffff00) {
      if (auto color = parse(m_settings.value("command." + std::to_string(code))))
        return glacier::Color::fromHex(*color);
    }
    if (*rgb == 0x8d66c6 && (code == 355 || code == 655 || code == 356 || code == 357 || code == 657))
      return glacier::Color::fromHex(m_script);
    for (const auto& entry : m_palette) {
      if (entry.original == *rgb)
        return glacier::Color::fromHex(entry.ink);
    }
    return glacier::Color::fromHex(*rgb);
  }

private:
  static std::optional<std::uint32_t> parse(std::string_view value) {
    if (value.size() != 7 || value.front() != '#')
      return {};
    std::uint32_t rgb{};
    const auto last = value.data() + value.size();
    const auto [end, error] = std::from_chars(value.data() + 1, last, rgb, 16);
    if (error != std::errc{} || end != last)
      return {};
    return rgb;
  }
  struct Entry {
    const char* name;
    std::uint32_t original;
    std::uint32_t ink;
  };
  glacier::Settings m_settings;
  std::uint32_t m_script;
  std::vector<Entry> m_palette{{"dialogue", 0x8d66c6, 0xc9a3ff}, {"comments", 0x008000, 0x86d59c}, {"flow", 0x268bd2, 0x72c7ff},   {"variables", 0xcb6a6a, 0xff8d88}, {"party", 0xff8c00, 0xffb865},
                               {"system", 0xd33682, 0xf58dca},   {"movement", 0xc87a7a, 0xf8aa98}, {"screen", 0x808000, 0xd3d779}, {"wait", 0xdc143c, 0xff7996},      {"pictures", 0x817dff, 0xada6ff},
                               {"audio", 0x008080, 0x5cdbce},    {"map", 0xff1493, 0xff89bd},      {"scenes", 0x1e90ff, 0x81afff}, {"battle", 0x6c71c4, 0xb3b4ff},    {"details", 0x808080, 0xb2bbc8},
                               {"emphasis", 0xffff00, 0xffda75}, {"plain", 0xffffff, 0xdee5ed}};
};
} // namespace editor
