#pragma once
#include "glacier/Glacier.hpp"
#include <array>

namespace editor {
struct Preferences {
  enum Option { Grid, Guides, Dotted, Rounded, SystemColors, Light, Animations, Shadows, Contrast, Borders, Toolbar, Icons, Movable, VSync, Count };
  std::array<bool, Count> checked{false, true, false, true, false, false, true, true, true, true, true, true, true, false};
  int scale = 100;
  int alignment = 0;
  bool operator==(const Preferences&) const = default;
  static Preferences read(const glacier::Settings& settings);
  void write(glacier::Settings& settings) const;
  void applyAlignment() const;
};

class SettingsDialog final : public glacier::Dialog {
public:
  SettingsDialog();
  void open(const Preferences& current, int page = 0);
  void layout(glacier::Rect area);
  void handle(glacier::render::Renderer&, const glacier::render::InputEvent&, glacier::Rect area);
  void render(glacier::render::Renderer&, const glacier::Theme&) override;
  glacier::Signal<Preferences> applied;

private:
  void apply();
  Preferences draft() const;
  Preferences m_baseline;
  glacier::TabWidget* m_tabs;
  std::array<glacier::Widget, 3> m_pages;
  std::array<glacier::CheckBox*, Preferences::Count> m_options{};
  std::array<glacier::RadioButton*, 4> m_alignment{};
  glacier::SpinBox* m_scale;
  glacier::Label* m_scaleLabel;
  glacier::Label* m_alignmentLabel;
  glacier::DialogButtonBox m_box;
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::PushButton* m_close;
  std::vector<glacier::AbstractButton*> m_clickable;
};
} // namespace editor
