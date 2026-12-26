#pragma once
#include "Editor/Project/Git/GitController.hpp"
#include "Editor/Project/Git/GitHistoryView.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <filesystem>
#include <functional>
#include <utility>
#include <vector>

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
    return m_controller.model().busy() || m_controller.model().loadingBase();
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

  struct FileTree {
    glacier::TreeView* view{};
    std::vector<int> leaves;
    std::vector<int> visible;

    void indexFiles();
    [[nodiscard]] int selected() const;
  };

  void populateFiles(FileTree& tree, bool working);
  [[nodiscard]] int selected() const;
  void showFile(int row);
  void showHunk(int index);
  void refreshContext(int gap, bool fromTop);
  void updateHunk(int index);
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
  FileTree m_workFiles;
  FileTree m_files;
  glacier::Widget* m_hunkBar{};
  glacier::Label *m_hunkTitle{}, *m_hunkCount{};
  glacier::PushButton *m_previousHunk{}, *m_nextHunk{};
  int m_file{-1};
  std::vector<int> m_hunkChanges;
  int m_hunk{};
  glacier::DiffView* m_preview{};
  glacier::PushButton *m_changes{}, *m_history{}, *m_refresh{}, *m_stage{}, *m_unstage{}, *m_commit{}, *m_pull{}, *m_push{}, *m_confirm{}, *m_cancel{}, *m_close{};
  glacier::Vec2 m_pointer{};
  glacier::ScopedConnection m_translation;
  bool m_ready{}, m_loading{};
};
} // namespace editor
