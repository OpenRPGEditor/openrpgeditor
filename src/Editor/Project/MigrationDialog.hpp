#pragma once

#include "Editor/Project/ProjectMigration.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include <filesystem>
#include <optional>

namespace editor {
class ExitOverlay;

class MigrationDialog final : public glacier::Dialog {
public:
  explicit MigrationDialog(std::span<const SettingsConflict> conflicts);

  [[nodiscard]] bool ready() const {
    return m_ready;
  }

  [[nodiscard]] glacier::Widget* control(std::string_view id) const;
  [[nodiscard]] bool collect(std::span<SettingsDecision> decisions) const;
  void layout(glacier::Rect viewport);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);

private:
  using Side = glacier::LineDiff::Side;

  struct Draft {
    SettingsDecision decision;
    std::vector<std::optional<Side>> changes;
    int selected{};
    bool valid{true};
  };

  bool setup();
  void chooseAll(SettingsChoice choice);
  void review();
  void selectFile(int index);
  void choose(Side side, bool whole);
  void update();
  void updateChange(int index);
  std::span<const SettingsConflict> m_conflicts;
  std::vector<Draft> m_drafts;
  glacier::JsonLayout* m_warning{};
  glacier::JsonLayout* m_review{};
  glacier::JsonLayout* m_active{};
  glacier::TableView* m_files{};
  glacier::TableView* m_changes{};
  glacier::DiffView* m_diff{};
  glacier::PushButton* m_apply{};
  glacier::CheckBox* m_backup{};
  glacier::Label* m_status{};
  glacier::Vec2 m_pointer{};
  int m_file{-1};
  bool m_loading{};
  bool m_ready{};
};

[[nodiscard]] MigrationResult offerSettingsMigration(glacier::render::Renderer& renderer, const glacier::Theme& theme, const std::filesystem::path& root, ExitOverlay* exit = nullptr);
} // namespace editor
