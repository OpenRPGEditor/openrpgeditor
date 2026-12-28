#ifndef ORE_EDITOR_PROJECT_GIT_GIT_MODEL_HPP
#define ORE_EDITOR_PROJECT_GIT_GIT_MODEL_HPP

#include "Editor/Project/Git/GitRepository.hpp"
#include <atomic>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>

namespace editor::git {
struct Completion {
  Operation operation;
  Failure failure;
  std::string detail;
  bool headChanged{};

  [[nodiscard]] bool showing() const {
    return operation == Operation::Diff || operation == Operation::History;
  }

  explicit operator bool() const {
    return failure == Failure::None;
  }
};

// Only the editor thread changes the published snapshot. The worker runs a
// single operation against the state the user saw when requesting it.
class GitModel final {
public:
  void setProject(std::filesystem::path root);
  void requestBase(std::string blob);
  [[nodiscard]] std::optional<std::string> pollBase();

  [[nodiscard]] bool loadingBase() const {
    return m_reader.joinable();
  }

  bool start(Operation operation, int row = -1, std::string message = {});
  [[nodiscard]] std::optional<Completion> poll();

  [[nodiscard]] const Snapshot& state() const {
    return m_state;
  }

  [[nodiscard]] bool available() const {
    return m_state.available();
  }

  [[nodiscard]] bool busy() const {
    return m_worker.joinable();
  }

  [[nodiscard]] bool writing() const;

private:
  std::filesystem::path m_root;
  Snapshot m_state;
  Operation m_operation{Operation::Refresh};
  Result m_incoming;
  std::atomic<bool> m_finished{};
  // Join before destroying the result slot or the completion flag.
  std::jthread m_worker;

  std::string m_requested;
  std::optional<std::string> m_base;
  std::atomic<bool> m_read{};
  std::jthread m_reader;
};
} // namespace editor::git

#endif
