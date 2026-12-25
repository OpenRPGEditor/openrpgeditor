#pragma once
#include "Editor/Project/Git/GitProcess.hpp"

namespace editor::git {
struct Change {
  std::string path;
  char index{};
  char worktree{};

  [[nodiscard]] bool staged() const {
    return index != ' ' && index != '?';
  }

  [[nodiscard]] bool unstaged() const {
    return worktree != ' ';
  }

  [[nodiscard]] bool conflict() const {
    return index == 'U' || worktree == 'U' || (index == worktree && (index == 'A' || index == 'D'));
  }

  bool operator==(const Change&) const = default;
};

struct Commit {
  std::string id;
  std::string date;
  std::string subject;
};

struct Snapshot {
  std::filesystem::path root;
  std::string branch, head, remote, upstream, fetchUrl, pushUrl;
  std::vector<Change> changes;
  std::vector<Commit> history;
  std::string stagedState;
  bool conflicts{};

  [[nodiscard]] bool available() const {
    return !root.empty();
  }

  [[nodiscard]] bool tracking() const {
    return !remote.empty() && !upstream.empty();
  }
};

enum class Operation {
  Refresh,
  Diff,
  History,
  Stage,
  Unstage,
  Commit,
  Pull,
  Push
};

enum class Failure {
  None,
  Unavailable,
  UnsafeConfig,
  Changed,
  Invalid,
  Conflict,
  Dirty,
  Git,
  Limit
};

struct Result {
  Snapshot state;
  std::string detail;
  Failure failure{};

  explicit operator bool() const {
    return failure == Failure::None;
  }
};

class Repository {
public:
  explicit Repository(const std::filesystem::path& directory, std::stop_token stop = {});
  [[nodiscard]] Result read() const;
  [[nodiscard]] Result execute(Operation operation, const Snapshot& expected, int row = -1, const std::string& message = {}) const;

private:
  std::filesystem::path m_root;
  Process m_git;
};
} // namespace editor::git
