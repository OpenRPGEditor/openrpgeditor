#include "Editor/Scripting/Plugins/PluginProjectStore.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
constexpr auto MAX_FILE_BYTES = 16 * 1024 * 1024;

std::string field(const Json& object, const char* key, const std::string& fallback = {}) {
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : fallback;
}
} // namespace

bool PluginProjectStore::readText(const fs::path& file, std::string& text) {
  std::error_code ec;
  if (!fs::is_regular_file(file, ec) || fs::file_size(file, ec) > MAX_FILE_BYTES || ec) {
    return false;
  }

  std::ifstream stream(file, std::ios::binary);
  if (!stream) {
    return false;
  }

  text.assign(std::istreambuf_iterator<char>(stream), {});
  return !stream.bad();
}

// Prepare every script and layout before publishing any of them. Each
// replacement leaves the old path readable right up to the rename.
bool PluginProjectStore::writeFiles(const std::vector<Change>& changes) {
  using File = rpgm::AtomicFile;
  std::vector<std::unique_ptr<File>> staged;
  std::error_code ec;
  const auto unchanged = [&](const Change& file) {
    if (!file.original) {
      return fs::symlink_status(file.path, ec).type() == fs::file_type::not_found;
    }

    std::string current;
    return readText(file.path, current) && current == *file.original;
  };

  for (const auto& file : changes) {
    auto output = std::make_unique<File>(file.path);
    if (!unchanged(file) || !output->stage(file.contents) || !unchanged(file)) {
      return false;
    }

    staged.push_back(std::move(output));
  }

  std::size_t committed = 0;
  for (const auto& file : changes) {
    if (!unchanged(file) || !staged.at(committed)->commit(file.original ? File::Mode::Replace : File::Mode::Create)) {
      break;
    }

    ++committed;
  }

  if (committed == changes.size()) {
    return true;
  }

  // Roll back completed files only if nobody changed them in the meantime.
  while (committed != 0) {
    const auto& file = changes.at(--committed);
    std::string current;
    if (!readText(file.path, current) || current != file.contents) {
      continue;
    }

    if (file.original) {
      File restore(file.path);
      if (restore.stage(*file.original) && readText(file.path, current) && current == file.contents) {
        (void)restore.commit();
      }
    } else {
      fs::remove(file.path, ec);
    }
  }

  return false;
}

bool PluginProjectStore::describe(const Path& file, Project& project) {
  std::error_code ec;
  auto path = fs::absolute(file, ec).lexically_normal();
  if (ec) {
    return false;
  }

  if (fs::is_directory(path, ec)) {
    path /= "meta.json";
  }

  if (path.extension() == ".as") {
    project.name = path.stem().string();
    project.file = path;
    project.layout = path;
    project.layout.replace_extension(".json");
    return true;
  }

  if (path.filename() != "meta.json") {
    return false;
  }

  std::string text;
  if (!readText(path, text)) {
    return false;
  }

  const auto meta = Json::parse(text, nullptr, false);
  if (!meta.is_object()) {
    return false;
  }

  const auto root = path.parent_path();
  const auto main = field(meta, "main-script", "main");
  if (main.empty() || Path(main).has_parent_path() || main == "." || main == "..") {
    return false;
  }

  project.name = field(meta, "name", root.filename().string());
  project.version = field(meta, "version");
  project.identifier = field(meta, "identifier");
  project.author = field(meta, "author");
  project.file = root / "src" / (main + ".as");
  project.layout = root / "layout.json";
  return !fs::is_symlink(project.file.parent_path(), ec) && !fs::is_symlink(project.file, ec);
}

std::vector<PluginProjectStore::Project> PluginProjectStore::discover(const Path& projectRoot, const Path& userRoot, const Project& current) {
  std::vector<Project> projects;
  std::set<Path> scanned;
  for (const auto& root : ore::script::PluginPaths::search(projectRoot, userRoot)) {
    if (root.empty()) {
      continue;
    }

    std::error_code ec;
    for (fs::directory_iterator it(root, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
      if (!it->is_directory(ec) || (it->is_symlink(ec) && !ore::script::PluginPaths::installed(root))) {
        continue;
      }

      std::error_code error;
      const auto folder = fs::canonical(it->path(), error);
      if (error || !scanned.insert(folder).second || fs::is_symlink(folder / "meta.json", error)) {
        continue;
      }

      Project project;
      if (describe(it->path(), project) && std::ranges::none_of(projects, [&](const auto& item) {
            return item.file == project.file;
          })) {
        projects.push_back(std::move(project));
      }
    }
  }

  if (!current.file.empty() && std::ranges::none_of(projects, [&current](const auto& item) {
        return item.file == current.file;
      })) {
    projects.push_back(current);
  }

  std::ranges::sort(projects, {}, &Project::name);
  return projects;
}

bool PluginProjectStore::create(const Path& root, std::string_view script, std::string_view layout, Project& project) {
  std::error_code ec;
  const auto name = root.filename().string();
  std::string identifier = "local.";
  for (const unsigned char letter : name) {
    identifier += ((letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9')) ? static_cast<char>(letter) : '_';
  }

  const auto metadata = Json{{"name", name}, {"identifier", identifier}, {"version", "1.0.0"}, {"main-script", "main"}, {"type", "plugin"}, {"compiled", false}}.dump(2) + "\n";
  if (!fs::create_directories(root / "src", ec) || !writeFiles({
                                                       {.path = root / "meta.json", .contents = metadata, .original = std::nullopt},
                                                       {.path = root / "src" / "main.as", .contents = script, .original = std::nullopt},
                                                       {.path = root / "layout.json", .contents = layout, .original = std::nullopt},
                                                   })) {
    return false;
  }

  project = {.file = root / "src" / "main.as", .layout = root / "layout.json", .name = name, .version = "1.0.0", .identifier = identifier};
  return true;
}

} // namespace editor
