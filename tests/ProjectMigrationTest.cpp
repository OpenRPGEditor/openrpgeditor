#include "Editor/Project/ProjectMigration.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>

namespace {
namespace fs = std::filesystem;
struct TemporaryProject {
  fs::path path;
  ~TemporaryProject() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};
std::string read(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}
} // namespace

#define CHECK(test)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(test)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "Failed on line %d\n", __LINE__);                                                                                                                                           \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

int main() {
  using namespace editor;
  using enum MigrationResult;
  std::error_code error;
  TemporaryProject game{fs::temp_directory_path(error) / ("ore-migration-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))};
  CHECK(!error);
  const auto root = game.path;
  const auto old = root / "editor";
  const auto current = root / "oreconfig";
  CHECK(fs::create_directories(root / "data", error));
  CHECK(migrateProjectSettings(root, {}) == Completed && !fs::exists(current));
  CHECK(fs::create_directories(old / "names", error));
  std::ofstream(old / "names/ja") << "old";
  CHECK(migrateProjectSettings(root, {}) == Completed && !fs::exists(old));
  CHECK(read(current / "names/ja") == "old");
  CHECK(fs::create_directories(old / "names", error));
  CHECK(fs::create_directories(old / "extra/maps", error));
  std::ofstream(old / "extra/maps/file") << "move";
  std::ofstream(old / "names/ja") << "new text";
  std::ofstream(old / "names/same") << "equal";
  std::ofstream(current / "names/same") << "equal";
  std::ofstream(current / "config.json") << "existing";
  std::ofstream(old / "config.json") << "other";
  std::ofstream(current / "config.json.editor.bak") << "saved";
  int conflicts = 0;
  CHECK(migrateProjectSettings(root, [&](const auto&) { return ++conflicts == 2 ? SettingsChoice::Cancel : SettingsChoice::UseCurrent; }) == Cancelled);
  CHECK(conflicts == 2 && read(old / "extra/maps/file") == "move" && !fs::exists(current / "extra"));
  CHECK(read(old / "names/ja") == "new text" && read(current / "names/ja") == "old");
  CHECK(migrateProjectSettings(root, [&](const auto&) {
          std::ofstream(current / "raced") << "another writer";
          return SettingsChoice::UseCurrent;
        }) == Failed);
  CHECK(read(old / "config.json") == "other");
  conflicts = 0;
  CHECK(migrateProjectSettings(root, [&](const auto& path) {
          ++conflicts;
          return path == "config.json" ? SettingsChoice::UseCurrent : SettingsChoice::UsePrevious;
        }) == Completed);
  CHECK(!fs::exists(old) && conflicts == 2);
  CHECK(read(current / "names/ja") == "new text" && read(current / "names/ja.oreconfig.bak") == "old");
  CHECK(read(current / "config.json") == "existing" && read(current / "config.json.editor.bak") == "saved");
  CHECK(read(current / "config.json.editor.bak.2") == "other" && read(current / "names/same") == "equal");
  CHECK(read(current / "extra/maps/file") == "move");
  CHECK(fs::create_directories(old / "config.json", error));
  std::ofstream(old / "config.json/part") << "nested";
  CHECK(migrateProjectSettings(root, [](const auto&) { return SettingsChoice::UseCurrent; }) == Completed);
  CHECK(read(current / "config.json.editor.bak.3/part") == "nested");
  CHECK(fs::create_directory(old, error));
  fs::create_directory_symlink(root / "data", old / "link", error);
  if (!error) {
    CHECK(migrateProjectSettings(root, {}) == Failed);
    CHECK(fs::is_symlink(old / "link") && !fs::exists(current / "link"));
  }
  return 0;
}
