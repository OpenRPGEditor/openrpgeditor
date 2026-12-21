#include "Editor/Database/BattleTest.hpp"
#include "glacier/core/Translation.hpp"
#include <array>
#include <chrono>
#include <fstream>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>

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
  return bool(out);
}
} // namespace

BattleTest::~BattleTest() {
  if (m_process) {
    SDL_KillProcess(m_process, true);
    SDL_DestroyProcess(m_process);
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
  if (!m_process) {
    clear();
  }

  return false;
}

bool BattleTest::prepare(rpgm::DatabaseDocuments& documents, int troopId, const Overlay& overlay) {
  poll();
  if (m_process) {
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

  for (auto name : {"js", "audio", "img", "css", "fonts", "icon", "movies", "effects", "libs"}) {
    if (!fs::is_directory(root / name, ec)) {
      continue;
    }

    fs::create_directory_symlink(root / name, temporary / name, ec);
    if (ec) {
      return fail(trFormat("Cannot link {} in the temporary game. Check directory link permissions.", name));
    }
  }

  // MV and MZ both load their regular database list with a Test_ prefix.
  constexpr std::array files{"Actors.json", "Classes.json", "Skills.json",     "Items.json",    "Weapons.json",      "Armors.json", "Enemies.json",
                             "Troops.json", "States.json",  "Animations.json", "Tilesets.json", "CommonEvents.json", "System.json", "MapInfos.json"};
  for (std::string_view file : files) {
    const auto input = documents.open(documents.directory() / file);
    if (!input) {
      return fail(trFormat("Cannot load {} for the battle test.", file));
    }

    auto value = input->value();
    if (overlay) {
      overlay(file, value);
    }

    if (file == "System.json") {
      if (!value.is_object() || !value.contains("testBattlers") || !value["testBattlers"].is_array() || value["testBattlers"].empty()) {
        return fail(tr("Configure at least one battle test party member in System."));
      }

      value["testTroopId"] = troopId;
      // The MZ starter can predate its installed scripts. Newer runtimes
      // assume these editor defaults exist before constructing battle windows.
      if (auto advanced = value.find("advanced"); advanced != value.end() && advanced->is_object()) {
        if (!advanced->contains("windowOpacity")) {
          (*advanced)["windowOpacity"] = 192;
        }

        if (!advanced->contains("screenScale")) {
          (*advanced)["screenScale"] = 1;
        }

        if (!advanced->contains("picturesUpperLimit")) {
          (*advanced)["picturesUpperLimit"] = 100;
        }
      }
    } else if (!value.is_array()) {
      return fail(trFormat("Invalid database file {}.", file));
    } else if (file == "Troops.json" && (troopId < 1 || size_t(troopId) >= value.size() || !value[troopId].is_object() || !value[troopId].contains("members") ||
                                         !value[troopId]["members"].is_array() || value[troopId]["members"].empty())) {
      return fail(tr("Choose a troop with at least one enemy."));
    }

    if (!writeDocument(temporary / "data" / std::format("Test_{}", file), value)) {
      return fail(trFormat("Cannot stage {} for the battle test.", file));
    }
  }

  Json package = {{"name", temporary.filename().string()}, {"main", "index.html?btest"}, {"window", {{"title", tr("Battle Test")}, {"width", 816}, {"height", 624}}}};
  if (!writeDocument(temporary / "package.json", package)) {
    return fail(tr("Cannot write the battle test manifest."));
  }

  return true;
}

bool BattleTest::launch() {
  if (m_process || m_directory.empty()) {
    return fail(tr("Prepare the battle test before launching it."));
  }

  const auto* runtime = SDL_getenv("ORE_NWJS");
  const auto utf8 = m_directory.u8string();
  const std::string path(utf8.begin(), utf8.end());
  const auto profile = "--user-data-dir=" + path + "/profile";
  const char* args[] = {runtime && *runtime ? runtime : "nw", profile.c_str(), "--disable-background-networking", "--disable-component-update", "--no-first-run", path.c_str(), "btest", nullptr};
  m_process = SDL_CreateProcess(args, false);
  if (!m_process) {
    return fail(tr("Cannot launch NW.js. Install nw on PATH or set ORE_NWJS to the executable path."));
  }

  return true;
}

void BattleTest::poll() {
  if (!m_process) {
    return;
  }

  int code{};
  if (!SDL_WaitProcess(m_process, false, &code)) {
    return;
  }

  SDL_DestroyProcess(m_process);
  m_process = nullptr;
  clear();
  m_error = code ? trFormat("NW.js exited with code {}.", code) : std::string{};
}
} // namespace editor
