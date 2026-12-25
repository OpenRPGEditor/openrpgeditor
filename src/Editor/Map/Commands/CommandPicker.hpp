#pragma once
#include "glacier/Glacier.hpp"
#include <nlohmann/json_fwd.hpp>

namespace editor {
class CommandPicker final : public glacier::Dialog {
public:
  using Caption = std::string (*)(int);
  explicit CommandPicker(Caption caption);
  void open(bool mz, int current = 0);

  [[nodiscard]] int selection() const {
    return m_selection;
  }

  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<const nlohmann::ordered_json&> presetSelected;

private:
  struct Preset {
    std::string name, commands;
  };

  void loadPresets();
  void updatePresets(int invalid = 0);
  std::vector<Preset> m_presets;
  glacier::ComboBox* m_preset{};
  bool m_showPresets{};

  struct Entry {
    int code;
    int tab;
    int column;
    int row;
    glacier::PushButton* button;
  };

  void translate();
  void showTab(int index);
  void focus(glacier::Widget* widget);
  void navigate(int dx, int dy);
  Caption m_caption;
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_buttonRow{};
  glacier::TabWidget* m_tabs{};
  std::vector<Entry> m_entries;
  glacier::PushButton* m_cancel{};
  glacier::PushButton* m_pressed{};
  glacier::DialogButtonBox m_footer;
  int m_selection{};
  bool m_mz{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
