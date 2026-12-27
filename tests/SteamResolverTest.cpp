#include "Editor/App/SteamResolver.hpp"
#include <filesystem>
#include <format>
#include <fstream>
#include <iomanip>
#include <ios>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {
struct Fixture {
  fs::path root;

  explicit Fixture(fs::path folder)
  : root(std::move(folder)) {}

  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

bool makeFolder(const fs::path& folder) {
  std::error_code ec;
  fs::create_directories(folder, ec);
  return !ec;
}

bool writeFile(const fs::path& path, std::string_view text) {
  if (!makeFolder(path.parent_path())) {
    return false;
  }

  std::ofstream output(path, std::ios::binary);
  output << text;
  output.close();
  return output.good();
}

std::string quotedPath(const fs::path& path) {
  const auto bytes = path.u8string();
  std::ostringstream output;
  output << std::quoted(std::string(bytes.begin(), bytes.end()));
  return output.str();
}
} // namespace

#define CHECK(expr)                                                                                                                                                                                    \
  if (const auto passed = static_cast<bool>(expr); !passed) {                                                                                                                                          \
    std::cerr << "Check failed at line " << __LINE__ << " (" << #expr << ")\n";                                                                                                                        \
    return 1;                                                                                                                                                                                          \
  }

int main() {
  std::error_code ec;
  const auto build = fs::canonical(".", ec);
  CHECK(!ec);
  const auto root = build / "steam-resolver-fixture";
  CHECK(fs::create_directory(root, ec));

  const Fixture fixture{root};
  const auto first = root / "Steam";
  const auto second = root / "Extra client";
  const auto primary = first / "steamapps";
  const auto legacy = root / "Legacy" / "SteamApps";
  const auto games = root / u8"Jeux \u65e5\u672c" / "steamapps";
  const auto ignored = root / "Ignored" / "steamapps";
  const auto maker = games / "common" / "Custom MV";
  const auto fallback = legacy / "common" / "RPG Maker MZ";

  CHECK(makeFolder(primary / "common" / "RPG Maker MV"));
  CHECK(makeFolder(primary / "common" / "First game"));
  CHECK(makeFolder(legacy / "common" / "Duplicate game"));
  CHECK(makeFolder(fallback));
  CHECK(makeFolder(maker));
  CHECK(makeFolder(ignored / "common" / "Ignored game"));

  // Mix legacy and current layouts, including an escaped native path on Windows.
  const auto hidden = quotedPath(ignored.parent_path());
  const auto library = quotedPath(games.parent_path());
  const auto old = quotedPath(legacy.parent_path());
  const auto folders = std::format(
      "\xef\xbb\xbf\"LibraryFolders\" {{ // main client\r\n"
      "\"0\" {{ \"path\" {} apps {{ path {} }} }} "
      "\"1\" {{ label \"\" path\n{} }} 2 {{ path {} }} nonnumeric {{ path {} }} 3 \"../relative\" }}",
      quotedPath(first), hidden, library, library, hidden);
  CHECK(writeFile(primary / "libraryfolders.vdf", folders));
  CHECK(writeFile(second / "config/libraryfolders.vdf", "LibraryFolders { 1 " + old + " }"));
  CHECK(writeFile(ignored / "appmanifest_55.acf", "AppState { appid 55 installdir \"Ignored game\" }"));
  CHECK(writeFile(primary / "appmanifest_42.acf", R"(AppState { appid 42 name "Game \"A\" // one" installdir "First game" StateFlags 6 })"));
  CHECK(writeFile(legacy / "appmanifest_42.acf", R"(AppState { appid 42 name Other installdir "Duplicate game" })"));
  CHECK(writeFile(games / "appmanifest_363890.acf", R"("APPSTATE" {
    "AppID" "363890" "name" "RPG Maker MV"
    "InstallDir" "Custom MV"
    "StateFlags" "4"
    "UserConfig" { "installdir" "Ignored" }
  })"));

  const editor::SteamResolver resolver({first, root / "Does not exist", first, second});
  CHECK(resolver.installPath(363890, "RPG Maker MV") == maker);
  CHECK(resolver.installPath(1096900).empty());
  CHECK(fs::equivalent(resolver.installPath(1096900, "RPG Maker MZ"), fallback, ec));
  CHECK(resolver.installPath(42) == primary / "common" / "First game");
  CHECK(resolver.installPath(55).empty());
  CHECK(resolver.installPath(0, "First game").empty());
  CHECK(resolver.installPath(99, "../common/First game").empty());

  // Partial installs, stale paths, a misnamed manifest, and malformed data must
  // not hide good installations in other libraries.
  CHECK(writeFile(primary / "appmanifest_363890.acf", R"(AppState { appid 363890 installdir "RPG Maker MV" StateFlags 1 })"));
  CHECK(writeFile(primary / "appmanifest_60.acf", R"(AppState { appid 60 installdir "First game" StateFlags 2 })"));
  CHECK(writeFile(primary / "appmanifest_61.acf", R"(AppState { appid 61 installdir Missing })"));
  CHECK(writeFile(primary / "appmanifest_62.acf", R"(AppState { appid 63 installdir "First game" })"));
  CHECK(writeFile(primary / "appmanifest_63.acf", R"(AppState { appid 63 installdir "First game" )"));
  CHECK(writeFile(primary / "appmanifest_64.acf", R"(AppState { appid 64 installdir "../common/First game" })"));
  CHECK(writeFile(primary / "appmanifest_65.acf", R"(AppState { appid 65 installdir "First game" name "truncated })"));
  CHECK(writeFile(primary / "appmanifest_66.acf", R"(AppState { appid 66 installdir "First game" StateFlags bogus })"));
  CHECK(writeFile(primary / "appmanifest_67.acf", R"(AppState { appid 67 installdir "First game" } })"));
  CHECK(writeFile(primary / "appmanifest_68.acf", R"(AppState { appid 68 Config { installdir "First game" } })"));

  CHECK(resolver.installPath(363890) == maker);
  CHECK(resolver.installPath(60).empty());
  const auto apps = resolver.installedApps();
  CHECK(apps.size() == 2);
  CHECK(apps.at(0).id == 42 && apps.at(0).name == "Game \"A\" // one" && apps.at(0).directory == resolver.installPath(42));
  CHECK(apps.at(1).id == 363890 && apps.at(1).directory == maker);

  // Reject the complete file if a group is unclosed. The primary library and
  // subsequent clients remain available.
  CHECK(writeFile(primary / "libraryfolders.vdf", "libraryfolders { 1 { path " + hidden + " }"));
  const editor::SteamResolver damaged({first, second});
  CHECK(damaged.installPath(55).empty());
  CHECK(damaged.installPath(42) == resolver.installPath(42));
  CHECK(fs::equivalent(damaged.installPath(1096900, "RPG Maker MZ"), fallback, ec));
  CHECK(damaged.installPath(363890, "RPG Maker MV").empty());

  const editor::SteamResolver isolated(std::vector<fs::path>{});
  CHECK(isolated.installedApps().empty());
  CHECK(isolated.installPath(363890, "RPG Maker MV").empty());
  return 0;
}
