#include "Editor/Project/Git/GitGraph.hpp"
#include "Editor/Project/Git/GitProcess.hpp"
#include "Editor/Project/Git/GitRepository.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>
#include <source_location>
#include <string>
#include <system_error>
#include <vector>

namespace {
namespace fs = std::filesystem;
namespace git = editor::git;

bool require(bool ok, std::source_location source = std::source_location::current()) {
  if (!ok) {
    std::println(stderr, "GitGraphTest failed at line {}", source.line());
  }

  return ok;
}

bool verifyGraph() {
  std::vector<git::Commit> history{
      {.id = "merge", .parents = {"left", "right"}}, {.id = "right", .parents = {"base"}}, {.id = "left", .parents = {"base"}}, {.id = "unrelated"}, {.id = "base"},
  };
  git::layoutGraph(history);
  const auto& merge = history.front().graph;
  const auto& right = history.at(1).graph;
  const auto& left = history.at(2).graph;
  const auto& unrelated = history.at(3).graph;
  const auto& base = history.back().graph;
  if (!require(!merge.incoming && merge.lane == 0 && merge.outgoing == std::vector{0, 1}) ||
      !require(right.incoming && right.lane == 1 && right.through == std::vector{0} && right.outgoing == std::vector{1}) ||
      !require(left.incoming && left.lane == 0 && left.through == std::vector{1} && left.outgoing == std::vector{1}) ||
      !require(!unrelated.incoming && unrelated.outgoing.empty() && unrelated.lane == 0 && unrelated.through == std::vector{1}) ||
      !require(base.incoming && base.lane == 1 && base.through.empty() && base.outgoing.empty() && !base.continues)) {
    return false;
  }

  history.pop_back();
  git::layoutGraph(history);
  if (!require(history.back().graph.continues && history.back().graph.through == std::vector{1})) {
    return false;
  }

  history = {{.id = "tip", .parents = {"one", "two", "three"}}, {.id = "other", .parents = {"two"}}};
  git::layoutGraph(history);
  return require(history.front().graph.outgoing == std::vector{0, 1, 2} && history.back().graph.lane == 3 && !history.back().graph.incoming && history.back().graph.outgoing == std::vector{1} &&
                 history.back().graph.continues);
}

struct Fixture {
  const fs::path& root;

  explicit Fixture(const fs::path& path)
  : root(path) {}

  Fixture(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  ~Fixture() {
    std::error_code error;
    fs::remove_all(root, error);
  }
};
} // namespace

int main() {
  if (!verifyGraph()) {
    return EXIT_FAILURE;
  }

  std::error_code error;
  const auto root = fs::temp_directory_path(error) / std::format("ore-git-graph-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (!require(!error && fs::create_directory(root, error))) {
    return EXIT_FAILURE;
  }

  const Fixture cleanup{root};
  const git::Process command(root);
  if (!command.run({"--version"})) {
    return 77;
  }

  if (!require(command.run({"init", "-b", "main"}) && command.run({"config", "user.name", "Graph Test"}) && command.run({"config", "user.email", "test@example.invalid"})) ||
      !require(command.run({"commit", "--allow-empty", "-m", "base"}) && command.run({"checkout", "-b", "feature,one"}) && command.run({"commit", "--allow-empty", "-m", "side, work"})) ||
      !require(command.run({"update-ref", "refs/remotes/origin/feature", "HEAD"}) && command.run({"checkout", "main"}))) {
    return EXIT_FAILURE;
  }

  const git::Repository repository(root);
  const auto before = repository.read();
  if (!require(before && before.state.history.size() == 2)) {
    return EXIT_FAILURE;
  }

  const auto& side = before.state.history.front();
  if (!require(!side.head && side.subject == "side, work" && side.parents.size() == 1 && side.parents.front() == before.state.head) ||
      !require(std::ranges::contains(side.branches, "feature,one") && std::ranges::contains(side.branches, "origin/feature")) ||
      !require(before.state.history.back().head && before.state.history.back().branches == std::vector<std::string>{"main"})) {
    return EXIT_FAILURE;
  }

  // Remove every ref to the side commit without moving HEAD.
  if (!require(command.run({"branch", "-D", "feature,one"}) && command.run({"update-ref", "-d", "refs/remotes/origin/feature"})) ||
      !require(repository.execute(git::Operation::History, before.state, 0).failure == git::Failure::Changed)) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
