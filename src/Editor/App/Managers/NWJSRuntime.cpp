#include "Editor/App/Managers/NWJSRuntime.hpp"
#include "Editor/App/StartupProject.hpp"
#include "Editor/App/SteamResolver.hpp"
#include "Editor/App/UserData.hpp"
#include "glacier/core/Process.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace editor {
namespace fs = std::filesystem;

namespace {
using glacier::tr;
using glacier::trFormat;
using Sources = NWJSRuntime::Sources;

#ifdef _WIN32
constexpr auto PLATFORM = "win";
constexpr auto PROGRAM = "nw.exe";
constexpr auto SEPARATOR = ';';
#elifdef __APPLE__
constexpr auto PLATFORM = "osx";
constexpr auto PROGRAM = "nwjs.app/Contents/MacOS/nwjs";
constexpr auto SEPARATOR = ':';
#else
constexpr auto PLATFORM = "linux";
constexpr auto PROGRAM = "nw";
constexpr auto SEPARATOR = ':';
#endif

#if defined(_M_X64) || defined(__x86_64__)
constexpr auto ARCHITECTURE = "x64";
#elif defined(_M_ARM64) || defined(__aarch64__)
constexpr auto ARCHITECTURE = "arm64";
#elif defined(_M_IX86) || defined(__i386__)
constexpr auto ARCHITECTURE = "ia32";
#else
constexpr auto ARCHITECTURE = "unknown";
#endif

std::string environment(const char* name) {
#ifdef _WIN32
  const auto* value = _wgetenv(fs::path(name).c_str());
  if (!value) {
    return {};
  }

  const auto bytes = fs::path(value).u8string();
  return {bytes.begin(), bytes.end()};
#else
  const auto* value = std::getenv(name); // NOLINT(concurrency-mt-unsafe) The editor only reads the process environment.
  return (value != nullptr) ? value : "";
#endif
}

Sources automatic() {
  Sources sources;
  sources.environment = environment("ORE_NWJS");
  const auto paths = environment("PATH");
  std::string_view remaining = paths;
  while (!remaining.empty()) {
    const auto end = remaining.find(SEPARATOR);
    auto part = remaining.substr(0, end);
    if (part.size() > 1 && part.front() == '"' && part.back() == '"') {
      part = part.substr(1, part.size() - 2);
    }

    const auto path = startup::path(part);
    if (path.is_absolute()) {
      sources.paths.push_back(path);
    }

    if (end == std::string_view::npos) {
      break;
    }

    remaining.remove_prefix(end + 1);
  }

  return sources;
}

bool executable(const fs::path& path) {
  std::error_code error;
  if (!path.is_absolute() || !fs::is_regular_file(path, error)) {
    return false;
  }

#ifdef _WIN32
  return _wcsicmp(path.extension().c_str(), L".exe") == 0;
#else
  return ::access(path.c_str(), X_OK) == 0;
#endif
}

fs::path lookup(std::string_view text, const Sources& sources) {
  auto file = startup::path(text);
  if (file.empty() || file.has_parent_path() || file.has_root_name()) {
    return file;
  }

  for (const auto& folder : sources.paths) {
    auto candidate = folder / file;
#ifdef _WIN32
    if (!candidate.has_extension()) {
      candidate += ".exe";
    }
#endif

    if (executable(candidate)) {
      return candidate;
    }
  }

  return {};
}

struct Version {
  std::array<int, 3> parts{};
  std::string name;
};

bool parse(Version& version) {
  if (!version.name.starts_with('v')) {
    return false;
  }

  const auto* start = version.name.data() + 1;
  const auto* end = version.name.data() + version.name.size();
  for (auto& part : version.parts) {
    const auto [next, error] = std::from_chars(start, end, part);
    if (error != std::errc{} || part < 0) {
      return false;
    }

    if (next == end) {
      return &part == &version.parts.back();
    }

    if (*next != '.') {
      return false;
    }

    start = next + 1;
  }

  return false;
}

std::vector<Version> versions(const fs::path& directory) {
  if (!directory.is_absolute()) {
    return {};
  }

  std::vector<Version> result;
  std::error_code error;
  for (fs::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error)) {
    Version version{.name = NWJSRuntime::pathText(entry->path().filename())};
    if (parse(version)) {
      result.push_back(std::move(version));
    }
  }

  std::ranges::sort(result, [](const Version& left, const Version& right) {
    return left.parts != right.parts ? left.parts > right.parts : left.name < right.name;
  });
  return result;
}
} // namespace

std::string_view NWJSRuntime::platformId() noexcept {
  return PLATFORM;
}

std::string_view NWJSRuntime::architectureId() noexcept {
  return ARCHITECTURE;
}

std::string_view NWJSRuntime::executableName() noexcept {
  return PROGRAM;
}

std::string NWJSRuntime::pathText(const fs::path& path) {
  const auto bytes = path.generic_u8string();
  return {bytes.begin(), bytes.end()};
}

NWJSRuntime::Sources NWJSRuntime::sources() {
  auto result = automatic();
  const auto home = userDataDirectory();
  if (!home.empty()) {
    result.versions = home / "nwjs_versions";
  }

  const SteamResolver steam;
  result.makerMV = steam.installPath(363890, "RPG Maker MV");
  result.makerMZ = steam.installPath(1096900, "RPG Maker MZ");
#ifdef _WIN32
  result.system = startup::path(environment("ProgramFiles")) / "nwjs" / PROGRAM;
#elifdef __APPLE__
  result.system = fs::path("/Applications") / PROGRAM;
#else
  result.system = "/opt/nwjs/nw";
#endif

  return result;
}

std::string NWJSRuntime::resolve(std::string_view saved, const Sources* sources) {
  if (!saved.empty()) {
    const auto file = startup::path(saved);
    return executable(file) ? pathText(file) : std::string{};
  }

  const auto defaults = (sources != nullptr) ? Sources{} : automatic();
  const auto& locations = (sources != nullptr) ? *sources : defaults;
  if (!locations.environment.empty()) {
    const auto file = lookup(locations.environment, locations);
    return executable(file) ? pathText(file) : std::string{};
  }

  for (const auto* command : {"nw", "nwjs"}) {
    const auto file = lookup(command, locations);
    if (!file.empty()) {
      return pathText(file);
    }
  }

  return {};
}

NWJSRuntime::Start NWJSRuntime::start(glacier::Process& process, const fs::path& directory, std::string_view saved, Test test, std::uint16_t port) {
  const auto runtime = startup::path(resolve(saved));
  if (runtime.empty()) {
    return Start::Missing;
  }

  std::vector<std::string> arguments{"--user-data-dir=" + pathText(directory / "profile"), "--disable-background-networking", "--disable-component-update", "--no-first-run"};
  if (test == Test::Game) {
    arguments.emplace_back("--remote-debugging-address=127.0.0.1");
    arguments.push_back("--remote-debugging-port=" + std::to_string(port));
  }

  arguments.push_back(pathText(directory));
  arguments.emplace_back(test == Test::Game ? "test" : "btest");
  process.setWorkingDirectory(directory);
  return process.start(runtime, arguments) ? Start::Started : Start::Failed;
}

std::vector<NWJSRuntime::Installation> NWJSRuntime::discover(const Sources& locations) {
  std::vector<Installation> result;
  std::set<fs::path> known;
  const auto add = [&](const fs::path& file, std::string label, const std::string& version = {}) {
    if (!executable(file)) {
      return;
    }

    std::error_code error;
    const auto target = fs::canonical(file, error);
    if (!error && known.insert(target).second) {
      result.push_back({.label = std::move(label), .executable = pathText(file), .version = version});
    }
  };

  // Preserve the original manager's newest-first order and SDK preference.
  for (const auto& version : versions(locations.versions)) {
    const auto base = locations.versions / version.name / PLATFORM / ARCHITECTURE;
    add(base / "sdk" / PROGRAM, trFormat("{} (SDK)", version.name), version.name);
    add(base / "runtime" / PROGRAM, trFormat("{} (Release)", version.name), version.name);
  }

  if (!locations.environment.empty()) {
    add(lookup(locations.environment, locations), tr("Environment (ORE_NWJS)"));
  }

  for (const auto* command : {"nw", "nwjs"}) {
    add(lookup(command, locations), trFormat("{} on PATH", command));
  }

  add(locations.system, tr("System installation"));
#ifdef _WIN32
  add(locations.makerMV / "nwjs-win-test/game.exe", tr("RPG Maker MV (SDK)"));
  add(locations.makerMV / "nwjs-win/Game.exe", tr("RPG Maker MV (Release)"));
  add(locations.makerMZ / "nwjs-win/nw.exe", tr("RPG Maker MZ"));
#elifdef __APPLE__
  add(locations.makerMV / "nwjs-mac" / PROGRAM, tr("RPG Maker MV"));
  add(locations.makerMZ / "nwjs-mac" / PROGRAM, tr("RPG Maker MZ"));
#else
  add(locations.makerMV / "nwjs-lnx/nw", tr("RPG Maker MV"));
  add(locations.makerMZ / "nwjs-lnx/nw", tr("RPG Maker MZ"));
#endif

  return result;
}
} // namespace editor
