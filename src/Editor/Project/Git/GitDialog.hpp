#pragma once
#include "Editor/Project/Git/GitController.hpp"
#include "Editor/Project/Git/GitHistoryView.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include <filesystem>
#include <functional>
#include <utility>

namespace editor {
class GitDialog final : public glacier::Dialog {
public:
  GitDialog();
  void setProject(std::filesystem::path projectRoot);

  void setCanPull(std::function<bool()> canPull) {
    m_controller.setCanPull(std::move(canPull));
  }

  void poll();

  [[nodiscard]] bool available() const {
    return m_controller.model().available();
  }

  [[nodiscard]] bool busy() const {
    return m_controller.model().busy();
  }

  [[nodiscard]] bool writing() const {
    return m_controller.model().writing();
  }

  bool open();
  void layout(glacier::Rect area);
  void handle(glacier::render::Renderer&, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer&, const glacier::Theme&) override;
  glacier::Signal<> pulled;

private:
  using Operation = git::Operation;
  bool setup();
  void start(Operation operation, int row = -1);
  void confirm(Operation operation);
  void update();
  void populate();
  void details(std::string_view text);
  void preview(int row);
  void setHistory(bool history);

  git::GitController m_controller;
  git::GitHistoryView m_graph;
  glacier::JsonLayout* m_form{};
  glacier::Label *m_branch{}, *m_status{};
  glacier::Label* m_question{};
  glacier::LineEdit* m_message{};
  glacier::TableView *m_paths{}, *m_summary{};
  glacier::DiffView* m_preview{};
  glacier::PushButton *m_changes{}, *m_history{}, *m_refresh{}, *m_stage{}, *m_unstage{}, *m_commit{}, *m_pull{}, *m_push{}, *m_confirm{}, *m_cancel{}, *m_close{};
  glacier::Vec2 m_pointer{};
  glacier::ScopedConnection m_translation;
  bool m_ready{}, m_loading{};
};
} // namespace editor
