#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Project/FilenameCheck.hpp"
#include "Editor/Project/FilenameNormalizer.hpp"
#include "glacier/core/CommandLineParser.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <memory>
#include <print>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Documents = rpgm::DatabaseDocuments;
using editor::FilenameCheck;
using editor::FilenameNormalizer;

enum class Exit : std::uint8_t {
  Clean = 0,
  Remaining = 1,
  Invalid = 2,
  Failed = 3,
};

fs::path projectRoot(const fs::path& folder) {
  std::error_code error;
  auto root = fs::canonical(folder, error);
  if (error) {
    return {};
  }

  if (!FilenameNormalizer::resolve(root, "data", FilenameNormalizer::Kind::Directory).empty()) {
    return root;
  }

  const auto www = FilenameNormalizer::resolve(root, "www", FilenameNormalizer::Kind::Directory);
  if (www.empty() || FilenameNormalizer::resolve(root / www, "data", FilenameNormalizer::Kind::Directory).empty()) {
    return {};
  }

  return root / www;
}

Documents::Input readDatabase(Documents& documents, std::string_view name) {
  const auto root = documents.directory().parent_path();
  const auto file = FilenameNormalizer::resolve(root, rpgm::files::projectRelative(name));
  if (file.empty()) {
    return {};
  }

  const auto input = Documents::read(root / file);
  if (input) {
    documents.publish(rpgm::files::dataFile(documents.directory(), name), input);
  }

  return input;
}

bool loadProject(FilenameCheck& check, const fs::path& root) {
  auto documents = std::make_shared<Documents>(root / "data");
  const auto system = readDatabase(*documents, rpgm::files::SYSTEM);
  const auto maps = readDatabase(*documents, rpgm::files::MAP_INFOS);
  if (!system || !system->value().is_object() || !maps || !maps->value().is_array()) {
    std::println(stderr, "Expected readable, unambiguous data/System.json and data/MapInfos.json.");
    return false;
  }

  std::vector<int> ids;
  for (const auto& map : maps->value()) {
    if (map.is_null()) {
      continue;
    }

    const auto id = map.find("id");
    if (id == map.end() || !id->is_number_integer() || *id <= 0 || *id > std::numeric_limits<int>::max()) {
      std::println(stderr, "Invalid map ID in MapInfos.json.");
      return false;
    }

    ids.push_back(id->get<int>());
  }

  const auto& settings = system->value();
  const bool mz = !FilenameNormalizer::resolve(root, "js/rmmz_core.js").empty() ||
                  (FilenameNormalizer::resolve(root, "js/rpg_core.js").empty() && (settings.contains("advanced") || settings.contains("tileSize")));
  check.setProject(std::move(documents), mz, std::move(ids));
  return true;
}

void waitForScan(FilenameCheck& check) {
  while (check.busy()) {
    if (!check.update()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
}

bool configureExtensions(FilenameCheck& check, const glacier::CommandLineParser& args) {
  for (const auto& extension : args.values("--extension")) {
    constexpr std::string_view valid = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    constexpr std::size_t limit = 16;
    if (!extension.starts_with('.') || extension.size() < 2 || extension.size() > limit + 1 || extension.find_first_not_of(valid, 1) != std::string::npos) {
      std::println(stderr, "Expected a dot followed by 1 to 16 ASCII letters or digits.");
      return false;
    }

    check.addEditorExtension("CLI", extension);
  }

  const bool use = args.has("--use-plugin-extensions");
  if (use || args.has("--scan-plugins")) {
    check.scanPlugins();
    waitForScan(check);
    for (const auto& entry : check.candidates()) {
      if (use && !check.registered(entry.extension)) {
        check.setRegistered(entry.extension, true);
      }

      std::println("{} {} ({})", entry.plugin, entry.extension, check.registered(entry.extension) ? "enabled" : "candidate");
    }
  }

  return true;
}

bool automatic(const FilenameCheck::Issue& issue) {
  return issue.editable && !issue.suggested.empty();
}

void report(const FilenameCheck& check) {
  for (const auto& issue : check.issues()) {
    const auto* action = issue.rename ? "rename" : "reference";
    std::println("[{}] {} {}: {} | {} -> {}", automatic(issue) ? action : "manual", issue.file, issue.pointer, issue.message, issue.current, issue.suggested);
  }

  std::println("{} issue(s)", check.issues().size());
}

bool applySuggestions(FilenameCheck& check) {
  bool ok = true;
  // The model reports database renames before references inside those files.
  // A single path may also occur in the extension scan. Prefer the full name.
  std::set<std::string> renamed;
  std::size_t row{};
  const auto limit = check.issues().size();
  for (std::size_t attempt = 0; attempt < limit && row < check.issues().size(); ++attempt) {
    const auto& issue = check.issues().at(row);
    if (!automatic(issue) || (issue.rename && !renamed.insert(issue.current).second)) {
      ++row;
      continue;
    }

    // Successful edits remove the row. Keep the replacement alive across apply.
    const auto replacement = issue.suggested;
    if (!check.apply(row, replacement)) {
      std::println(stderr, "Could not apply {}: {}", replacement, check.status());
      ++row;
      ok = false;
    }
  }

  return ok;
}

Exit run(std::span<const char* const> arguments) {
  glacier::CommandLineParser args(
      "ore_normalize [options] PROJECT\nInspect an MV or MZ project or deployment. Dry run by default.\n"
      "Exit codes: 0 clean, 1 unresolved issues, 2 invalid arguments or project, 3 write failure.");
  args.add({.name = "--apply", .description = "Save unambiguous fixes and verify the result"});
  args.add({.name = "--extension", .description = "Include an additional suffix (repeatable)", .parameter = ".EXT", .repeatable = true});
  args.add({.name = "--scan-plugins", .description = "Report suffixes found in enabled plugins without running them"});
  args.add({.name = "--use-plugin-extensions", .description = "Scan and include suffixes found in enabled plugins"});
  if (!args.parse(arguments)) {
    std::println(stderr, "{}\n{}", args.error(), args.help());
    return Exit::Invalid;
  }

  if (args.has("--help")) {
    std::println("{}", args.help());
    return Exit::Clean;
  }

  if (args.positional().empty()) {
    std::println(stderr, "{}", args.help());
    return Exit::Invalid;
  }

  const auto root = projectRoot(FilenameNormalizer::path(args.positional()));
  if (root.empty()) {
    std::println(stderr, "No project data directory found in {} or its www folder.", args.positional());
    return Exit::Invalid;
  }

  FilenameCheck check;
  if (!loadProject(check, root) || !configureExtensions(check, args)) {
    return Exit::Invalid;
  }

  const bool apply = args.has("--apply");
  std::println("{}: {}", apply ? "Checking" : "Dry run", FilenameNormalizer::text(root));
  check.rescan();
  waitForScan(check);
  report(check);
  if (apply && !check.issues().empty()) {
    const bool ok = applySuggestions(check);
    std::println("{}", check.changed() ? "Saved changes. Verifying…" : "No changes saved.");
    check.rescan();
    waitForScan(check);
    report(check);
    if (!ok) {
      return Exit::Failed;
    }
  }

  return check.issues().empty() ? Exit::Clean : Exit::Remaining;
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
  const std::span arguments(argv, static_cast<std::size_t>(argc));
  std::vector<std::string> utf8;
  for (const auto* argument : arguments.subspan(1)) {
    utf8.push_back(FilenameNormalizer::text(fs::path(argument)));
  }

  std::vector<const char*> values;
  for (const auto& value : utf8) {
    values.push_back(value.c_str());
  }

  return static_cast<int>(run(values));
}
#else
int main(int argc, char** argv) {
  return static_cast<int>(run(std::span(argv, static_cast<std::size_t>(argc)).subspan(1)));
}
#endif
