#pragma once
#include "Editor/App/Settings/SettingsController.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include <array>

namespace editor {
struct SettingsUi {
  [[nodiscard]] int alignmentIndex() const;
  bool setup(glacier::Dialog& dialog);
  void layout(glacier::Dialog& dialog, glacier::Rect area);

  glacier::JsonLayout* frame{};
  glacier::TabWidget* tabs{};
  std::array<glacier::Widget, 4> pages;
  std::array<glacier::JsonLayout*, 4> forms{};
  Preferences::Options<glacier::CheckBox*> options{};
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
  SettingsController m_controller;
  bool m_ready = false;
  SettingsUi m_ui;
};
} // namespace editor
