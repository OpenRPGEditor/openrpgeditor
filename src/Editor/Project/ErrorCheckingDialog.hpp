#ifndef ORE_EDITOR_PROJECT_ERROR_CHECKING_DIALOG_HPP
#define ORE_EDITOR_PROJECT_ERROR_CHECKING_DIALOG_HPP

#include "Editor/Project/ErrorCheckingController.hpp"
#include "Editor/Project/FilenameCheck.hpp"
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
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"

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
  void rememberSelection();
  void updateActions();
  void apply();

  FilenameCheck m_check;
  ErrorCheckingController m_controller;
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

#endif
