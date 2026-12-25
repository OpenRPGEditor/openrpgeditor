#pragma once
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/Glacier.hpp"
#include <array>

namespace editor {
struct Preferences {
  enum Option {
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
    Count
  };

  std::array<bool, Count> checked{false, true, false, true, false, false, true, true, true, true, true, true, true, false, false, true, false, false};
  int buttonSize = glacier::ToolBar::kDefaultButtonSize;
  int scale = 100;
  int alignment = 0;
  std::string uiFont = "Noto Sans";
  std::string commandFont = "M+ 1m";
  int uiFontSize = 15;
  int commandFontSize = 14;
  bool operator==(const Preferences&) const = default;
  static Preferences read(const glacier::Settings& settings);
  void write(glacier::Settings& settings) const;
  void applyAlignment() const;
};

struct SettingsUi {
  [[nodiscard]] int alignmentIndex() const;
  bool setup(glacier::Dialog& dialog);
  void layout(glacier::Dialog& dialog, glacier::Rect area);

  glacier::JsonLayout* frame{};
  glacier::TabWidget* tabs{};
  std::array<glacier::Widget, 4> pages;
  std::array<glacier::JsonLayout*, 4> forms{};
  std::array<glacier::CheckBox*, Preferences::Count> options{};
  std::array<glacier::RadioButton*, 4> alignment{};
  glacier::SpinBox* buttonSize{};
  glacier::SpinBox* scale{};

  struct FontControls {
    glacier::PushButton* family{};
    glacier::SpinBox* size{};
    glacier::PushButton* reset{};
  };

  std::array<FontControls, 2> fonts;
  glacier::DialogButtonBox box;
  glacier::DialogButtonBox::Buttons footer{};
  std::vector<glacier::AbstractButton*> clickable;

private:
  std::array<std::string, 4> tabTitles;
  glacier::ScopedConnection translationChanged;
};

class SettingsDialog final : public glacier::Dialog {
public:
  SettingsDialog();
  void open(const Preferences& current, int page = 0);
  void setAppliedVSync(bool enabled);
  void layout(glacier::Rect area);
  void handle(glacier::render::Renderer&, const glacier::render::InputEvent&, glacier::Rect area);
  void render(glacier::render::Renderer&, const glacier::Theme&) override;
  glacier::Signal<Preferences> applied;

private:
  void apply();
  void selectFont(size_t index);
  void setFonts(const Preferences& preferences);
  ObjectPicker m_picker;
  ObjectPicker::Objects m_families;
  size_t m_activeFont{};
  Preferences draft() const;
  Preferences m_baseline;
  bool m_ready = false;
  SettingsUi m_ui;
};
} // namespace editor
