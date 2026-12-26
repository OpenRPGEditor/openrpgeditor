#pragma once

#include "Editor/Project/Git/GitModel.hpp"
#include "Editor/Project/Git/GitPatch.hpp"
#include "Editor/Project/Git/GitRepository.hpp"
#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>

namespace editor::git {
struct Actions {
  bool enabled{};
  bool stage{};
  bool unstage{};
  bool commit{};
  bool pull{};
  bool push{};
  bool refresh{};
};

class GitController {
public:
  void setProject(std::filesystem::path root);

  void setCanPull(std::function<bool()> check) {
    m_canPull = std::move(check);
  }

  [[nodiscard]] const GitModel& model() const {
    return m_model;
  }

  [[nodiscard]] std::optional<Completion> poll() {
    return m_model.poll();
  }

  [[nodiscard]] const GitPatchSet& patches() const {
    return m_patches;
  }

  void selectFile(int file);
  bool pollContext();
  bool reveal(int index, bool fromTop);
  void loadPatch(std::string_view text, std::string_view staged, std::string_view unstaged);

  [[nodiscard]] bool history() const {
    return m_history;
  }

  void setHistory(bool history) {
    m_history = history;
    m_row = 0;
  }

  [[nodiscard]] int row() const {
    return m_row;
  }

  [[nodiscard]] bool confirming() const {
    return m_pending.has_value();
  }

  void cancel() {
    m_pending.reset();
  }

  [[nodiscard]] bool request(Operation operation);
  [[nodiscard]] std::optional<Operation> confirm();
  [[nodiscard]] Actions actions(int row, std::string_view message) const;
  [[nodiscard]] bool start(Operation operation, int row = -1, std::string_view message = {});

private:
  GitModel m_model;
  GitPatchSet m_patches;
  std::function<bool()> m_canPull;
  std::optional<Operation> m_pending;
  int m_file{-1};
  int m_row{};
  bool m_history{};
};
} // namespace editor::git
