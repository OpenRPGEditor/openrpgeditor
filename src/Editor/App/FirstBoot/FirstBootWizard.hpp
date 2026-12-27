#pragma once

#include "glacier/core/Settings.hpp"
#include "glacier/core/SettingsManager.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/dialogs/Wizard.hpp"
#include "glacier/widgets/input/ComboBox.hpp"

#include <array>

namespace editor {
class FirstBootWizard final : public glacier::Wizard {
public:
  explicit FirstBootWizard(glacier::SettingsManager& manager);
  static bool required(const glacier::Settings& settings, bool allowMissing = false);
  bool open(int page = 0, bool allowMissing = false);
  [[nodiscard]] bool allowsMissingEngines() const;

  void layout(glacier::Rect viewport) {
    layoutIn(viewport);
  }

  void poll();
  void handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  bool setup();
  bool validateMakers();
  bool validateProjects();
  bool finish();
  glacier::SettingsManager& m_manager;
  std::array<glacier::JsonLayout, 6> m_forms;
  std::array<glacier::ComboBox*, 2> m_versions{};
  glacier::CheckBox* m_allowMissing{};
  bool m_transient{};
  glacier::FileDialog m_picker;
  glacier::Vec2 m_cursor{};
  std::string m_folder;
  bool m_ready = false;
};
} // namespace editor
