#include "Editor/App/Managers/NWJSRuntime.hpp"
#include "Editor/App/Managers/NWJSPlayTest.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Process.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio> // IWYU pragma: keep
#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using editor::NWJSPlayTest;
using editor::NWJSRuntime;
using Clock = std::chrono::steady_clock;

#define CHECK(condition)                                                                                                                                                                               \
  if (const bool passed = static_cast<bool>(condition); !passed) {                                                                                                                                     \
    std::println(stderr, "{} failed at line {} ({})", __FILE__, __LINE__, #condition);                                                                                                                 \
    return false;                                                                                                                                                                                      \
  }

struct Fixture {
  fs::path root;

  explicit Fixture(fs::path path)
  : root(std::move(path)) {}

  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  ~Fixture() {
    std::error_code error;
    fs::remove_all(root, error);
  }
};

bool touch(const fs::path& file) {
  std::error_code error;
  fs::create_directories(file.parent_path(), error);
  if (error || !(std::ofstream(file) << "fixture")) {
    return false;
  }

#ifndef _WIN32
  fs::permissions(file, fs::perms::owner_exec, fs::perm_options::add, error);
#endif

  return !error;
}

bool discovery(const fs::path& root) {
  NWJSRuntime::Sources search;
  search.paths = {root / "empty", root / "bin"};
  search.versions = root / "nwjs_versions";
  const auto* binary = NWJSRuntime::platformId() == "win" ? "nw.exe" : "nw";
  const auto command = root / "bin" / binary;
  const auto explicitFile = root / "path with spaces" / binary;
  CHECK(touch(command) && touch(explicitFile));
  CHECK(NWJSRuntime::resolve({}, &search) == NWJSRuntime::pathText(command));
  search.environment = NWJSRuntime::pathText(explicitFile);
  CHECK(NWJSRuntime::resolve({}, &search) == search.environment);
  CHECK(NWJSRuntime::resolve(NWJSRuntime::pathText(command), &search) == NWJSRuntime::pathText(command));
  CHECK(NWJSRuntime::resolve("relative", &search).empty());
  CHECK(NWJSRuntime::resolve(NWJSRuntime::pathText(root / "missing"), &search).empty());
  search.environment = "missing";
  CHECK(NWJSRuntime::resolve({}, &search).empty());
  search.environment = "nw";
  CHECK(NWJSRuntime::resolve({}, &search) == NWJSRuntime::pathText(command));

  const auto file = [&](const char* version, const char* edition) {
    return search.versions / version / NWJSRuntime::platformId() / NWJSRuntime::architectureId() / edition / NWJSRuntime::executableName();
  };
  const auto latest = file("v0.120.0", "sdk");
  const auto release = file("v0.120.0", "runtime");
  const auto older = file("v0.9.10", "runtime");
  CHECK(touch(latest) && touch(release) && touch(older));
  CHECK(touch(file("v9.8", "sdk")) && touch(file("v0.9.10.invalid", "runtime")));
  search.system = command;
  const auto choices = NWJSRuntime::discover(search);
  CHECK(choices.size() == 4);
  CHECK(choices.at(0).version == "v0.120.0" && choices.at(0).executable == NWJSRuntime::pathText(latest));
  CHECK(choices.at(1).executable == NWJSRuntime::pathText(release));
  CHECK(choices.at(2).executable == NWJSRuntime::pathText(older));
  CHECK(choices.at(3).executable == NWJSRuntime::pathText(command));
  CHECK(NWJSRuntime::resolve({}, &search) == choices.at(3).executable);
  CHECK(NWJSRuntime::resolve(choices.at(0).executable, &search) == choices.at(0).executable);

  std::error_code error;
  CHECK(fs::remove(latest, error));
  CHECK(NWJSRuntime::resolve(choices.at(0).executable, &search).empty());
  CHECK(NWJSRuntime::discover(search).size() == 3);
  return true;
}

// The child is this test binary. It checks the actual argv and working
// directory without requiring or starting an NW.js installation.
bool child(const std::vector<std::string_view>& args) {
  std::error_code error;
  const auto folder = fs::current_path(error);
  CHECK(!error && args.size() >= 6);
  CHECK(args.at(0) == "--user-data-dir=" + NWJSRuntime::pathText(folder / "profile"));
  CHECK(args.at(args.size() - 2) == NWJSRuntime::pathText(folder));
  if (args.back() == "btest") {
    return args.size() == 6;
  }

  CHECK(args.back() == "test" && args.size() == 8);
  CHECK(std::ranges::find(args, "--remote-debugging-address=127.0.0.1") != args.end());
  CHECK(std::ranges::find(args, "--remote-debugging-port=9543") != args.end());
  CHECK(fs::is_regular_file(folder / "index.html", error) && fs::is_regular_file(folder / "package.json", error));
  CHECK(fs::is_directory(folder / "data", error) && fs::is_directory(folder / "js", error));
  CHECK(folder.filename().string().starts_with("ore-play-"));
  CHECK(fs::create_directory(folder / "profile", error));
  if (fs::exists(folder / "js" / "wait-for-stop", error)) {
    std::this_thread::sleep_for(std::chrono::seconds(5));
  }

  return true;
}

bool play(const fs::path& folder, const std::string& self) {
  using Error = NWJSPlayTest::Error;
  NWJSPlayTest play;
  glacier::Application::setDeveloperMode(false);
  CHECK(!play.launch(folder, self) && play.lastError() == Error::Project);
  std::error_code error;
  CHECK(fs::create_directories(folder / "data", error) && fs::create_directory(folder / "js", error));
  std::ofstream(folder / "index.html") << "<!doctype html>";
  CHECK(!play.launch(folder, self) && play.lastError() == Error::Manifest);
  const std::string manifest = R"({"name":"sample","main":"index.html","chromium-args":"--remote-debugging-port=9543 --other","extension":true})";
  std::ofstream(folder / "package.json") << manifest;
  CHECK(!play.launch(folder, "missing"));
#ifdef _WIN32
  if (play.lastError() == Error::Assets) {
    // A Windows user may lack permission to create directory symlinks.
    return true;
  }
#endif

  CHECK(play.lastError() == Error::Runtime && !play.error().empty());
  CHECK(play.launch(folder, self) && play.running() && play.port() == 9543);

  const auto deadline = Clock::now() + std::chrono::seconds(12);
  while (play.running() && Clock::now() < deadline) {
    play.poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  CHECK(!play.running() && play.lastError() == Error::None);
  CHECK(!fs::exists(folder / "profile", error));
  std::ifstream original(folder / "package.json");
  std::string line;
  CHECK(std::getline(original, line) && line == manifest);
  const auto marker = folder / "js" / "wait-for-stop";
  CHECK(touch(marker) && play.launch(folder, self));
  CHECK(!play.launch(folder, self) && play.running() && play.lastError() == Error::Busy);
  play.stop();
  play.stop();
  CHECK(!play.running() && play.lastError() == Error::None && play.error().empty());
  CHECK(fs::is_directory(folder / "data", error) && fs::is_regular_file(marker, error));
  CHECK(!fs::exists(folder / "profile", error));
  return true;
}
} // namespace

int main(int argc, char** argv) {
  if (argc > 1) {
    return child({argv + 1, argv + argc}) ? 0 : 1;
  }

  std::error_code error;
  const auto self = fs::absolute(argv[0], error);
  if (error) {
    return 1;
  }

  const auto root = fs::temp_directory_path(error) / std::format("ore runtime {}", Clock::now().time_since_epoch().count());
  if (error || !fs::create_directory(root, error)) {
    return 1;
  }

  const Fixture fixture{root};
  const auto program = NWJSRuntime::pathText(self);
  glacier::Process battle;
  if (NWJSRuntime::start(battle, root, program, NWJSRuntime::Test::Battle) != NWJSRuntime::Start::Started || !battle.waitForFinished(std::chrono::seconds(12)) || battle.status() != 0) {
    return 1;
  }

  return discovery(root) && play(root / "Game", program) ? 0 : 1;
}
