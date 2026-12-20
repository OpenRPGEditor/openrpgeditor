#include "Editor/Project/Git/GitRepository.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>

#define CHECK(condition)                                                                                                                                                                               \
  do {                                                                                                                                                                                                 \
    if (!(condition)) {                                                                                                                                                                                \
      std::fprintf(stderr, "GitRepositoryTest:%d: %s\n", __LINE__, #condition);                                                                                                                        \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)
namespace {
namespace fs = std::filesystem;
using namespace editor::git;
struct Fixture {
  fs::path root;
  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};
bool setup(const Process& git) { return git.run({"config", "user.name", "Editor Test"}) && git.run({"config", "user.email", "ore@example.invalid"}); }
} // namespace

int main() {
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore git test {}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directory(root, ec));
  Fixture cleanup{root};
  auto project = root / "demo";
  CHECK(fs::create_directory(project, ec));
  Repository missing(project);
  CHECK(!missing.read());
  Process git(project);
  if (!git.run({"--version"}))
    return 77;
  CHECK(git.run({"init", "-b", "main"}));
  CHECK(setup(git));
  CHECK(fs::create_directory(project / "child", ec));
  CHECK(!Repository(project / "child").read());
  CHECK(!Repository(project / "missing").read());
  const std::string path = "- [1] ; First draft.txt";
  std::ofstream(project / path) << "one\n";
  Repository repository(project);
  auto state = repository.read();
  CHECK(state && state.state.branch == "main" && state.state.changes.size() == 1 && state.state.changes[0].path == path);
  auto preview = repository.execute(Operation::Diff, state.state, 0);
  CHECK(preview && preview.detail.contains("+one"));
  state = repository.execute(Operation::Stage, state.state, 0);
  CHECK(state && state.state.changes[0].staged());
  state = repository.execute(Operation::Unstage, state.state, 0);
  CHECK(state && state.state.changes[0].index == '?' && fs::exists(project / path));
  state = repository.execute(Operation::Stage, state.state, 0);
  CHECK(!repository.execute(Operation::Commit, state.state, -1, " "));
  const auto hooks = project / ".git/hooks";
  fs::create_directories(hooks, ec);
  std::ofstream(hooks / "post-commit") << "#!/bin/sh\necho unsafe > hook-fired\n";
  fs::permissions(hooks / "post-commit", fs::perms::owner_exec, fs::perm_options::add, ec);
  CHECK(!ec);
  state = repository.execute(Operation::Commit, state.state, -1, "Initial ; $(date) [1]");
  CHECK(state && state.state.history.size() == 1 && state.state.history.front().subject == "Initial ; $(date) [1]" && !fs::exists(project / "hook-fired", ec));
  CHECK(repository.execute(Operation::History, state.state, 0).detail.contains("+one"));
  CHECK(git.run({"worktree", "add", "-b", "feature", "../worktree", "HEAD"}));
  CHECK(Repository(root / "worktree").read().state.branch == "feature");
  std::ofstream(project / path) << "two\n";
  CHECK(repository.execute(Operation::Stage, state.state, 0).failure == Failure::Changed);
  state = repository.read();
  state = repository.execute(Operation::Stage, state.state, 0);
  CHECK(state);
  std::ofstream(project / path) << "three\n";
  state = repository.read();
  CHECK(state.state.changes[0].staged() && state.state.changes[0].unstaged());
  preview = repository.execute(Operation::Diff, state.state, 0);
  CHECK(preview && preview.detail.contains("+two") && preview.detail.contains("+three"));
  state = repository.execute(Operation::Unstage, state.state, 0);
  CHECK(state && !state.state.changes[0].staged() && state.state.changes[0].unstaged());
  state = repository.execute(Operation::Stage, state.state, 0);
  state = repository.execute(Operation::Commit, state.state, -1, "Update");
  CHECK(state && state.state.changes.empty());
  CHECK(git.run({"init", "--bare", "-b", "main", "../bare"}));
  CHECK(git.run({"remote", "add", "origin", "../bare"}));
  CHECK(git.run({"push", "--set-upstream", "origin", "main"}));
  CHECK(git.run({"clone", "--local", "../bare", "../second"}));
  Process second(root / "second");
  CHECK(setup(second));
  std::ofstream(root / "second" / path) << "remote\n";
  CHECK(second.run({"commit", "-am", "Remote"}));
  CHECK(second.run({"push"}));
  state = repository.read();
  CHECK(state && state.state.tracking());
  std::ofstream(project / "local") << "new";
  CHECK(repository.execute(Operation::Pull, repository.read().state).failure == Failure::Dirty);
  CHECK(fs::remove(project / "local", ec));
  state = repository.execute(Operation::Pull, state.state);
  CHECK(state && state.state.history.front().subject == "Remote");
  std::ofstream(project / path) << "local\n";
  CHECK(git.run({"commit", "-am", "Local"}));
  state = repository.execute(Operation::Push, repository.read().state);
  CHECK(state);
  std::ofstream(root / "second" / path) << "diverged\n";
  CHECK(second.run({"commit", "-am", "Diverged"}));
  Repository other(root / "second");
  const auto divergent = other.read().state;
  CHECK(!other.execute(Operation::Push, divergent));
  CHECK(!other.execute(Operation::Pull, divergent));
  CHECK(other.read().state.head == divergent.head);
  CHECK(second.run({"fetch", "origin"}));
  CHECK(!second.run({"merge", "origin/main"}));
  auto conflict = other.read().state;
  CHECK(conflict.conflicts && other.execute(Operation::Stage, conflict, 0).failure == Failure::Conflict);
  CHECK(second.run({"add", "--", path}));
  CHECK(other.read().state.conflicts);
  CHECK(git.run({"config", "filter.local.clean", "never-run"}));
  CHECK(repository.read().failure == Failure::UnsafeConfig);
  return 0;
}
