#pragma once

#include "Editor/Project/FilenameCheck.hpp"
#include "glacier/Glacier.hpp"

namespace editor {
class ErrorCheckingDialog final : public glacier::Dialog {
public:
  ErrorCheckingDialog();

  [[nodiscard]] FilenameCheck& check() {
    return m_check;
  }

  bool open();

  void close() {
    reject();
  }

  void poll();
  void layout(glacier::Rect area);
  void handle(glacier::render::Renderer&, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  bool setup();
  void showPage(int index);
  void refresh();
  void selectIssue();
  void refreshCandidates();
  void updateRegistration();
  void toggleRegistration();
  void updateActions();
  void apply();

  FilenameCheck m_check;
  glacier::JsonLayout* m_form{};
  glacier::TabWidget* m_tabs{};
  glacier::Widget *m_overview{}, *m_filenames{}, *m_extensions{};
  glacier::TableView *m_issues{}, *m_candidates{};
  glacier::Label *m_total{}, *m_editable{}, *m_manual{}, *m_detail{}, *m_status{};
  glacier::LineEdit* m_replacement{};
  glacier::PushButton *m_review{}, *m_apply{}, *m_rescan{}, *m_previous{}, *m_next{}, *m_close{};
  glacier::PushButton *m_scanPlugins{}, *m_toggle{};
  glacier::Vec2 m_pointer{};
  bool m_ready{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
