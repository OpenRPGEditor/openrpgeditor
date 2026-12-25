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
  using enum editor::MigrationResult;
  std::error_code error;
  TemporaryProject game{fs::temp_directory_path(error) / ("ore-migration-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))};
  CHECK(!error);
  const auto root = game.path;
  const auto old = root / "editor";
  const auto current = root / "oreconfig";
  CHECK(fs::create_directories(root / "data", error));
  CHECK(editor::migrateProjectSettings(root, {}) == Completed && !fs::exists(current));
  CHECK(fs::create_directories(old / "names", error));
  std::ofstream(old / "names/ja") << "old";
  CHECK(editor::migrateProjectSettings(root, {}) == Completed && !fs::exists(old));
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
  CHECK(editor::migrateProjectSettings(root, [&](const auto&) {
          return ++conflicts == 2 ? editor::SettingsChoice::Cancel : editor::SettingsChoice::UseCurrent;
        }) == Cancelled);
  CHECK(conflicts == 2 && read(old / "extra/maps/file") == "move" && !fs::exists(current / "extra"));
  CHECK(read(old / "names/ja") == "new text" && read(current / "names/ja") == "old");
  CHECK(editor::migrateProjectSettings(root, [&](const auto&) {
          std::ofstream(current / "raced") << "another writer";
          return editor::SettingsChoice::UseCurrent;
        }) == Failed);
  CHECK(read(old / "config.json") == "other");
  conflicts = 0;
  CHECK(editor::migrateProjectSettings(root, [&](const auto& path) {
          ++conflicts;
          return path == "config.json" ? editor::SettingsChoice::UseCurrent : editor::SettingsChoice::UsePrevious;
        }) == Completed);
  CHECK(!fs::exists(old) && conflicts == 2);
  CHECK(read(current / "names/ja") == "new text" && read(current / "names/ja.oreconfig.bak") == "old");
  CHECK(read(current / "config.json") == "existing" && read(current / "config.json.editor.bak") == "saved");
  CHECK(read(current / "config.json.editor.bak.2") == "other" && read(current / "names/same") == "equal");
  CHECK(read(current / "extra/maps/file") == "move");
  CHECK(fs::create_directories(old / "config.json", error));
  std::ofstream(old / "config.json/part") << "nested";
  CHECK(editor::migrateProjectSettings(root, [](const auto&) {
          return editor::SettingsChoice::UseCurrent;
        }) == Completed);
  CHECK(read(current / "config.json.editor.bak.3/part") == "nested");

  // A review can be cancelled after several decisions, including mixed text.
  CHECK(fs::create_directories(old / "names", error));
  std::ofstream(old / "config.json") << R"({"x":2,"y":4})";
  std::ofstream(current / "config.json") << R"({"x":1,"y":3})";
  std::ofstream(old / "names/ja") << "text";
  std::ofstream(old / "names/unique") << "keep";
  std::ofstream(current / "names/local") << "local";
  CHECK(editor::mergeProjectSettings(root, [](auto, auto picks) {
          picks[0].choice = editor::SettingsChoice::UsePrevious;
          return false;
        }) == Cancelled);
  CHECK(!fs::exists(current / "names/unique") && read(current / "config.json") == R"({"x":1,"y":3})");
  CHECK(editor::mergeProjectSettings(root, [](auto, auto picks) {
          picks[0] = {editor::SettingsChoice::Combine, true, "{"};
          picks[1].choice = editor::SettingsChoice::UseCurrent;
          return true;
        }) == Failed);
  CHECK(!fs::exists(current / "config.json.oreconfig.bak"));
  // Simulate a writer which retained both the timestamp and byte count.
  const auto saved = fs::last_write_time(old / "names/ja", error);
  CHECK(!error);
  CHECK(editor::mergeProjectSettings(root, [&](auto, auto picks) {
          std::ofstream(old / "names/ja") << "edit";
          fs::last_write_time(old / "names/ja", saved, error);
          for (auto& pick : picks) {
            pick.choice = editor::SettingsChoice::UsePrevious;
          }

          return true;
        }) == Failed);
  CHECK(!error && read(old / "names/ja") == "edit" && read(current / "names/ja") == "new text");
  CHECK(editor::mergeProjectSettings(root, [](auto files, auto picks) {
          if (files.size() != 2 || files[0].relative != "config.json" || files[0].comparison != editor::Comparison::Text || files[1].relative != "names/ja") {
            return false;
          }

          picks[0] = {editor::SettingsChoice::Combine, true, R"({"x":1,"y":4})"};
          picks[1] = {editor::SettingsChoice::UsePrevious, false, {}};
          return true;
        }) == Completed);
  CHECK(!fs::exists(old) && read(current / "config.json") == R"({"x":1,"y":4})");
  CHECK(read(current / "config.json.oreconfig.bak") == R"({"x":1,"y":3})" && read(current / "config.json.editor.bak.4") == R"({"x":2,"y":4})");
  CHECK(read(current / "names/unique") == "keep" && read(current / "names/local") == "local");
  CHECK(read(current / "names/ja") == "edit" && !fs::exists(current / "names/ja.oreconfig.bak.2"));

  CHECK(fs::create_directory(old, error));
  std::ofstream(old / "names") << "replace folder";
  std::ofstream(old / "data.bin", std::ios::binary).write("a\0b", 3);
  std::ofstream(current / "data.bin") << "binary";
  CHECK(editor::mergeProjectSettings(root, [](auto files, auto picks) {
          if (files.size() != 2 || files[0].comparison != editor::Comparison::WholeFiles || files[1].comparison != editor::Comparison::Directory || !files[1].currentFolder) {
            return false;
          }

          picks[0].choice = editor::SettingsChoice::UseCurrent;
          picks[1].choice = editor::SettingsChoice::UsePrevious;
          return true;
        }) == Completed);
  CHECK(!fs::exists(old) && read(current / "names") == "replace folder" && read(current / "names.oreconfig.bak/unique") == "keep");
  CHECK(read(current / "data.bin") == "binary" && read(current / "data.bin.editor.bak") == std::string("a\0b", 3));

  CHECK(fs::create_directory(old, error));
  fs::create_directory_symlink(root / "data", old / "link", error);
  if (!error) {
    CHECK(editor::migrateProjectSettings(root, {}) == Failed);
    CHECK(fs::is_symlink(old / "link") && !fs::exists(current / "link"));
  }

  return 0;
}
