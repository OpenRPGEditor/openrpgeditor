#ifndef ORE_SETTINGS_CONTROLLER_HPP
#define ORE_SETTINGS_CONTROLLER_HPP

#include "glacier/core/Settings.hpp"
#include "glacier/widgets/bars/ToolBar.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include <magic_enum/magic_enum.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace editor {
struct Preferences {
  enum class Option : std::uint8_t {
    Grid,
    Guides,
    Dotted,
    Rounded,
    SystemColors,
    Light,
    Animations,
    Shadows,
    Contrast,
    Borders,
    Toolbar,
    Icons,
    Movable,
    VSync,
    PseudoTranslation,
    HideDisabledValues,
    GroupedObjects,
    ProjectFontFallback,
    Count,
  };

  using enum Option;

  struct Field {
    Option option;
    const char* key;
    bool enabled;
  };

  static constexpr std::array FIELDS{
      Field{.option = Grid, .key = "grid", .enabled = true},
      Field{.option = Guides, .key = "tree_lines", .enabled = true},
      Field{.option = Dotted, .key = "dotted", .enabled = false},
      Field{.option = Rounded, .key = "rounded", .enabled = true},
      Field{.option = SystemColors, .key = "system_colors", .enabled = false},
      Field{.option = Light, .key = "light", .enabled = false},
      Field{.option = Animations, .key = "animations", .enabled = true},
      Field{.option = Shadows, .key = "drop_shadows", .enabled = true},
      Field{.option = Contrast, .key = "contrast", .enabled = true},
      Field{.option = Borders, .key = "dock_borders", .enabled = true},
      Field{.option = Toolbar, .key = "toolbar", .enabled = true},
      Field{.option = Icons, .key = "icons", .enabled = true},
      Field{.option = Movable, .key = "movable", .enabled = true},
      Field{.option = VSync, .key = "vsync", .enabled = false},
      Field{.option = PseudoTranslation, .key = "pseudo_translation", .enabled = false},
      Field{.option = HideDisabledValues, .key = "hide_disabled_values", .enabled = true},
      Field{.option = GroupedObjects, .key = "grouped_objects", .enabled = false},
      Field{.option = ProjectFontFallback, .key = "project_font_fallback", .enabled = true},
  };

  static_assert(FIELDS.size() == magic_enum::enum_integer(Count));

  template <typename T>
  class Options {
  public:
    T& operator[](Option option) {
      return at(option);
    }

    const T& operator[](Option option) const {
      return at(option);
    }

    [[nodiscard]] T& at(Option option) {
      return m_values.at(magic_enum::enum_integer(option));
    }

    [[nodiscard]] const T& at(Option option) const {
      return m_values.at(magic_enum::enum_integer(option));
    }

    bool operator==(const Options&) const = default;

  private:
    std::array<T, FIELDS.size()> m_values{};
  };

  Preferences();
  Options<bool> checked;
  int buttonSize = glacier::ToolBar::DEFAULT_BUTTON_SIZE;
  int scale = 100;
  int alignment = 0;
  std::string uiFont = "Noto Sans";
  std::string commandFont = "M+ 1m";
  int uiFontSize = 15;
  int commandFontSize = 14;
  bool operator==(const Preferences&) const = default;
  static Preferences read(const glacier::Settings& settings);
  void write(glacier::Settings& settings) const;
  static std::optional<glacier::DialogAlignment> buttonAlignment(int alignment);
  void applyAlignment() const;
};

class SettingsController {
public:
  void open(const Preferences& current);
  [[nodiscard]] bool modified(const Preferences& draft) const;
  bool apply(const Preferences& draft);
  void setAppliedVSync(bool enabled);
  [[nodiscard]] static bool enabled(Preferences::Option option, const Preferences& draft);

private:
  Preferences m_baseline;
};
} // namespace editor

#endif
