#include "Editor/Database/BattleTest.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/App/Managers/NWJSRuntime.hpp"
#include "glacier/core/Translation.hpp"
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
using glacier::tr;
using glacier::trFormat;

bool writeDocument(const fs::path& file, const Json& value) {
  std::ofstream out(file, std::ios::binary);
  if (!out) {
    return false;
  }

  out << value.dump(-1, ' ', false, Json::error_handler_t::replace);
  out.close();
  return static_cast<bool>(out);
}
} // namespace

BattleTest::~BattleTest() {
  if (m_running) {
    m_process.stop();
  }

  clear();
}

void BattleTest::clear() {
  if (!m_directory.empty()) {
    std::error_code ec;
    fs::remove_all(m_directory, ec);
    m_directory.clear();
  }
}

bool BattleTest::fail(std::string reason) {
  m_error = std::move(reason);
  if (!m_running) {
    clear();
  }

  return false;
}

bool BattleTest::prepare(rpgm::DatabaseDocuments& documents, int troopId, const Overlay& overlay) {
  poll();
  if (m_running) {
    return fail(tr("Close the running battle test first."));
  }

  clear();
  m_error.clear();
  std::error_code ec;
  const auto root = fs::absolute(documents.directory(), ec).parent_path();
  if (ec || !fs::is_regular_file(root / "index.html", ec) || !fs::is_directory(root / "js", ec)) {
    return fail(tr("The project is missing index.html or its game scripts."));
  }

  const auto temporary = fs::temp_directory_path(ec) / std::format("ore-battle-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (ec || !fs::create_directory(temporary, ec)) {
    return fail(tr("Cannot create a temporary battle test directory."));
  }

  m_directory = temporary;
#ifndef _WIN32
  fs::permissions(temporary, fs::perms::owner_all, fs::perm_options::replace, ec);
  if (ec) {
    return fail(tr("Cannot restrict battle test directory access."));
  }
#endif
  if (!fs::create_directory(temporary / "data", ec) || !fs::copy_file(root / "index.html", temporary / "index.html", ec)) {
    return fail(tr("Cannot prepare the game entry point."));
  }

  for (const auto* name : {"js", "audio", "img", "css", "fonts", "icon", "movies", "effects", "libs"}) {
    if (!fs::is_directory(root / name, ec)) {
      continue;
    }

    fs::create_directory_symlink(root / name, temporary / name, ec);
    if (ec) {
      return fail(trFormat("Cannot link {} in the temporary game. Check directory link permissions.", name));
    }
  }

  // MV and MZ both load their regular database list with a Test_ prefix.
  for (const auto file : rpgm::files::CORE) {
    const auto input = documents.open(rpgm::files::dataFile(documents.directory(), file));
    if (!input) {
      return fail(trFormat("Cannot load {} for the battle test.", file));
    }

    auto value = input->value();
    if (overlay) {
      overlay(file, value);
    }

    if (file == rpgm::files::SYSTEM) {
      if (!value.is_object() || !value.contains("testBattlers") || !value.at("testBattlers").is_array() || value.at("testBattlers").empty()) {
        return fail(tr("Configure at least one battle test party member in System."));
      }

      value.update(Json{{"testTroopId", troopId}});
      // The MZ starter can predate its installed scripts. Newer runtimes
      // assume these editor defaults exist before constructing battle windows.
      if (const auto advanced = value.find("advanced"); advanced != value.end() && advanced->is_object()) {
        advanced->emplace("windowOpacity", 192);
        advanced->emplace("screenScale", 1);
        advanced->emplace("picturesUpperLimit", 100);
      }
    } else if (!value.is_array()) {
      return fail(trFormat("Invalid database file {}.", file));
    } else if (file == rpgm::files::TROOPS && (troopId < 1 || static_cast<std::size_t>(troopId) >= value.size() || !value.at(troopId).is_object() || !value.at(troopId).contains("members") ||
                                               !value.at(troopId).at("members").is_array() || value.at(troopId).at("members").empty())) {
      return fail(tr("Choose a troop with at least one enemy."));
    }

    if (!writeDocument(temporary / "data" / std::format("Test_{}", file), value)) {
      return fail(trFormat("Cannot stage {} for the battle test.", file));
    }
  }

  const Json package = {{"name", temporary.filename().string()}, {"main", "index.html?btest"}, {"window", {{"title", tr("Battle Test")}, {"width", 816}, {"height", 624}}}};
  if (!writeDocument(temporary / "package.json", package)) {
    return fail(tr("Cannot write the battle test manifest."));
  }

  return true;
}

bool BattleTest::launch(std::string_view saved) {
  if (m_running || m_directory.empty()) {
    return fail(tr("Prepare the battle test before launching it."));
  }

  switch (NWJSRuntime::start(m_process, m_directory, saved, NWJSRuntime::Test::Battle)) {
  case NWJSRuntime::Start::Missing:
    return fail(tr("Cannot find NW.js. Check the selected runtime, ORE_NWJS or PATH."));
  case NWJSRuntime::Start::Failed:
    return fail(trFormat("Cannot launch NW.js. {}", m_process.error()));
  case NWJSRuntime::Start::Started:
    m_running = true;
    return true;
  }

  return false;
}

void BattleTest::poll() {
  if (!m_running || m_process.running()) {
    return;
  }

  const int code = m_process.status();
  m_running = false;
  clear();
  m_error = code != 0 ? trFormat("NW.js exited with code {}.", code) : std::string{};
}
} // namespace editor
