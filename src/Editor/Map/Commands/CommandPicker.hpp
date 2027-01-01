#ifndef ORE_EDITOR_MAP_COMMANDS_COMMAND_PICKER_HPP
#define ORE_EDITOR_MAP_COMMANDS_COMMAND_PICKER_HPP

#include "Database/CommandPreset.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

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
  void loadPresets();
  void updatePresets(int invalid = 0);
  std::vector<rpgm::CommandPreset> m_presets;
  glacier::ComboBox* m_preset{};
  bool m_showPresets{};

  struct Entry {
    int code;
    int tab;
    int column;
    int row;
    int columns;
    glacier::PushButton* button;
  };

  bool bindPage(const glacier::JsonLayout& page);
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
  glacier::Rect m_bounds{};
  int m_selection{};
  bool m_mz{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor

#endif
