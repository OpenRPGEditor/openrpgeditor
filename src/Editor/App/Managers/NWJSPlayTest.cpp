#include "Editor/App/Managers/NWJSPlayTest.hpp"
#include "Database/PackageManifest.hpp"
#include "Editor/App/Managers/NWJSRuntime.hpp"
#include "glacier/core/Translation.hpp"
#include "Utils/AtomicFile.hpp"

#include <charconv>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>

namespace editor {
namespace {
namespace fs = std::filesystem;
using glacier::tr;
using glacier::trFormat;

std::uint16_t projectPort(const nlohmann::ordered_json& manifest, std::uint16_t fallback) {
  const auto args = manifest.find("chromium-args");
  if (args == manifest.end() || !args->is_string()) {
    return fallback;
  }

  // NW.js lets the project's command line override the requested port.
  const std::string_view text = args->get_ref<const std::string&>();
  constexpr std::string_view flag = "--remote-debugging-port=";
  const auto start = text.find(flag);
  if (start == std::string_view::npos) {
    return fallback;
  }

  const auto value = text.substr(start + flag.size());
  const auto digits = value.substr(0, value.find_first_not_of("0123456789"));
  std::uint16_t port{};
  const auto* first = digits.data();
  const auto* end = first + digits.size();
  const auto parsed = std::from_chars(first, end, port);
  return parsed.ec == std::errc{} && parsed.ptr == end && port != 0 ? port : fallback;
}
} // namespace

NWJSPlayTest::~NWJSPlayTest() {
  stop();
}

void NWJSPlayTest::cleanup() {
  if (!m_directory.empty()) {
    std::error_code error;
    fs::remove_all(m_directory, error);
    m_directory.clear();
  }
}

bool NWJSPlayTest::fail(Error error) {
  if (!m_running) {
    cleanup();
  }

  m_error = error;
  return false;
}

bool NWJSPlayTest::launch(const fs::path& root, std::string_view saved, std::uint16_t port) {
  poll();
  if (m_running) {
    return fail(Error::Busy);
  }

  std::error_code error;
  if (!root.is_absolute() || !fs::is_regular_file(root / "index.html", error) || !fs::is_directory(root / "js", error) || !fs::is_directory(root / "data", error)) {
    return fail(Error::Project);
  }

  ProjectFiles::PackageManifest package;
  if (!package.open(root / "package.json") || !package.exists()) {
    return fail(Error::Manifest);
  }

  const auto& manifest = package.document();
  m_port = projectPort(manifest, port != 0 ? port : 9222);
  const auto folder = fs::temp_directory_path(error) / std::format("ore-play-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (error || !fs::create_directory(folder, error)) {
    return fail(Error::Temporary);
  }

  m_directory = folder;
#ifndef _WIN32
  fs::permissions(folder, fs::perms::owner_all, fs::perm_options::replace, error);
  if (error) {
    return fail(Error::Temporary);
  }
#endif

  // Keep the manifest, Chromium profile and local game saves private.
  // Link large content folders just as BattleTest does.
  if (!fs::copy_file(root / "index.html", folder / "index.html", error) || !rpgm::writeFileAtomic(folder / "package.json", manifest.dump(), rpgm::AtomicFile::Mode::Create)) {
    return fail(Error::Temporary);
  }

  for (const auto* name : {"data", "js", "audio", "img", "css", "fonts", "icon", "movies", "effects", "libs", "node_modules"}) {
    if (!fs::is_directory(root / name, error)) {
      continue;
    }

    fs::create_directory_symlink(root / name, folder / name, error);
    if (error) {
      return fail(Error::Assets);
    }
  }

  switch (NWJSRuntime::start(m_process, m_directory, saved, NWJSRuntime::Test::Game, m_port)) {
  case NWJSRuntime::Start::Missing:
    return fail(Error::Runtime);
  case NWJSRuntime::Start::Failed:
    return fail(Error::Launch);
  case NWJSRuntime::Start::Started:
    m_error = Error::None;
    m_running = true;
    return true;
  }

  return false;
}

void NWJSPlayTest::poll() {
  if (!m_running || m_process.running()) {
    return;
  }

  m_running = false;
  m_error = m_process.status() != 0 ? Error::Exited : Error::None;
  cleanup();
}

void NWJSPlayTest::stop() {
  if (m_running) {
    m_process.stop();
    m_running = false;
    m_error = Error::None;
  }

  cleanup();
}

std::string NWJSPlayTest::error() const {
  switch (m_error) {
  case Error::Busy:
    return tr("Close the current play-test before starting another one.");
  case Error::Project:
    return tr("The project is missing index.html, data or game scripts.");
  case Error::Manifest:
    return tr("Check the project's package.json before starting a play-test.");
  case Error::Temporary:
    return tr("Could not prepare a temporary play-test directory.");
  case Error::Assets:
    return tr("Could not link the game files. Check directory link permissions.");
  case Error::Runtime:
    return tr("Cannot find NW.js. Check the selected runtime, ORE_NWJS or PATH.");
  case Error::Launch:
    return trFormat("Cannot launch NW.js. {}", m_process.error());
  case Error::Exited:
    return trFormat("NW.js exited with code {}.", m_process.status());
  case Error::None:
    return {};
  }

  return {};
}
} // namespace editor
