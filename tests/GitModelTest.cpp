#include "Editor/Project/Git/GitModel.hpp"
#include "Editor/Project/Git/GitProcess.hpp"
#include "Editor/Project/Git/GitRepository.hpp"
#include <print>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <source_location>
#include <system_error>
#include <thread>

namespace {
namespace fs = std::filesystem;
namespace git = editor::git;
using Clock = std::chrono::steady_clock;
using git::Operation;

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

bool require(bool ok, std::source_location source = std::source_location::current()) {
  if (!ok) {
    std::println(stderr, "GitModelTest failed at line {}", source.line());
  }

  return ok;
}

bool completed(git::GitModel& model, Operation expected, git::Failure failure = git::Failure::None) {
  const auto deadline = Clock::now() + std::chrono::seconds(15);
  while (model.busy() && Clock::now() < deadline) {
    if (const auto result = model.poll()) {
      const bool preview = expected == Operation::Diff || expected == Operation::History;
      return result->operation == expected && result->failure == failure && result->showing() == preview && (!preview || !*result || result->detail.contains("+original")) && !model.busy() &&
             !model.writing() && !model.poll();
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }

  return false;
}
} // namespace

int main() {
  std::error_code error;
  const auto root = fs::temp_directory_path(error) / std::format("ore-git-model-{}", Clock::now().time_since_epoch().count());
  if (!require(!error && fs::create_directory(root, error))) {
    return EXIT_FAILURE;
  }

  const Fixture cleanup{root};
  const auto first = root / "first";
  const auto second = root / "second";
  if (!require(fs::create_directory(first, error) && fs::create_directory(second, error))) {
    return EXIT_FAILURE;
  }

  const git::Process command(first);
  if (!command.run({"--version"})) {
    return 77;
  }

  if (!require(command.run({"init", "-b", "first"}) && git::Process(second).run({"init", "-b", "second"}))) {
    return EXIT_FAILURE;
  }

  std::ofstream(first / "note.txt") << "original\n";
  git::GitModel model;
  model.setProject(first);
  if (!require(model.busy() && !model.writing() && !model.available() && !model.start(Operation::Stage, 0)) ||
      !require(completed(model, Operation::Refresh) && model.available() && model.state().changes.size() == 1) ||
      !require(model.start(Operation::Diff, 0) && !model.writing() && completed(model, Operation::Diff)) ||
      !require(model.start(Operation::Stage, 0) && model.writing() && completed(model, Operation::Stage)) ||
      !require(!model.state().stagedState.empty() && model.state().changes.size() == 1 && model.state().changes.front().staged())) {
    return EXIT_FAILURE;
  }

  // An external edit invalidates the selected row. Report the failure and
  // publish the newer snapshot without unstaging anything.
  std::ofstream(first / "extra.txt") << "new\n";
  if (!require(model.start(Operation::Unstage, 0) && completed(model, Operation::Unstage, git::Failure::Changed)) ||
      !require(model.state().changes.size() == 2 && !model.state().stagedState.empty()) || !require(model.start(Operation::Diff, 0))) {
    return EXIT_FAILURE;
  }

  model.setProject(first);
  model.setProject(second);
  if (!require(!model.available() && model.busy() && completed(model, Operation::Refresh)) ||
      !require(model.state().branch == "second" && model.state().changes.empty() && model.state().stagedState.empty())) {
    return EXIT_FAILURE;
  }

  model.setProject({});
  return require(!model.busy() && !model.available() && !model.start(Operation::Refresh) && !model.poll()) ? EXIT_SUCCESS : EXIT_FAILURE;
}
