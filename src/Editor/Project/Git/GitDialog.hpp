#pragma once
#include "Editor/Project/Git/GitRepository.hpp"
#include "glacier/Glacier.hpp"
#include <atomic>
#include <functional>
#include <thread>

namespace editor {
class GitDialog final : public glacier::Dialog {
public:
  GitDialog();
  void setProject(std::filesystem::path projectRoot);

  void setCanPull(std::function<bool()> canPull) {
    m_canPull = std::move(canPull);
  }

  void poll();

  [[nodiscard]] bool available() const {
    return m_state.available();
  }

  [[nodiscard]] bool busy() const {
    return m_worker.joinable() || m_discover;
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

  std::filesystem::path m_root;
  git::Snapshot m_state;
  std::function<bool()> m_canPull;
  glacier::JsonLayout* m_form{};
  glacier::Label *m_branch{}, *m_question{}, *m_status{};
  glacier::LineEdit* m_message{};
  glacier::TableView *m_paths{}, *m_preview{};
  glacier::PushButton *m_changes{}, *m_history{}, *m_refresh{}, *m_stage{}, *m_unstage{}, *m_commit{}, *m_pull{}, *m_push{}, *m_confirm{}, *m_cancel{}, *m_close{};
  glacier::Vec2 m_pointer{};
  glacier::ScopedConnection m_translation;
  Operation m_operation = Operation::Refresh;
  std::optional<Operation> m_confirming;
  bool m_ready{}, m_discover{}, m_showHistory{}, m_loading{};
  int m_selected{};
  git::Result m_incoming;
  std::atomic<bool> m_finished{};
  // Last member so that all worker-owned state outlives the thread.
  std::jthread m_worker;
};
} // namespace editor
