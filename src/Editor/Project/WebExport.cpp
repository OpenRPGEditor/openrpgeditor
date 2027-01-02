#include "Editor/Project/WebExport.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/ProjectFiles.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <ios>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

Json readJson(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return Json::parse(input, nullptr, false);
}

bool packLanguage(const fs::path& folder, const fs::path& output) {
  std::error_code error;
  std::vector<fs::path> files;
  for (fs::directory_iterator it(folder, error); !error && it != fs::directory_iterator{}; it.increment(error)) {
    if (it->path().extension() == ".json") {
      files.push_back(it->path());
    }
  }

  if (error || files.empty()) {
    return false;
  }

  // Match the loader's sorted, first-definition-wins lookup without building
  // a second in-memory copy of the entire language.
  std::ranges::sort(files);
  std::unordered_set<std::string> keys;
  std::ofstream stream(output, std::ios::binary);
  stream << '{';
  const auto emit = [&](const std::string& key, const Json& value) {
    if (keys.insert(key).second) {
      if (keys.size() > 1) {
        stream << ',';
      }

      stream << Json(key) << ':' << value;
    }
  };

  for (const auto& file : files) {
    if (!fs::is_regular_file(fs::symlink_status(file, error))) {
      return false;
    }

    const auto data = readJson(file);
    if (data.is_array()) {
      emit(file.filename().string(), data);
    } else if (data.is_object()) {
      for (const auto& [key, value] : data.items()) {
        emit(key, value);
      }
    } else {
      return false;
    }
  }

  stream << '}';
  stream.close();
  return stream.good();
}

std::string packLocales(const fs::path& source, const fs::path& output) {
  const auto index = source / extensionFiles::LOCALES;
  const auto catalog = readJson(index);
  const auto languages = catalog.find("locales");
  if (languages == catalog.end() || !languages->is_object()) {
    return glacier::trFormat("Invalid language catalog in {}", index.string());
  }

  Json manifest = Json::object();
  if (catalog.contains("defaultLocale")) {
    manifest.emplace("defaultLocale", Json(catalog.at("defaultLocale")));
  }

  auto entries = Json::object();
  for (const auto& [code, language] : languages->items()) {
    if (code.empty() || code.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos || !language.is_object()) {
      return glacier::trFormat("Invalid language entry in {}", index.string());
    }

    const auto name = code + ".json";
    const auto target = output / name;
    std::error_code error;
    if (fs::is_directory(fs::symlink_status(source / code, error))) {
      if (!packLanguage(source / code, target)) {
        return glacier::trFormat("Could not pack language {}", code);
      }
    } else if (!fs::is_regular_file(fs::symlink_status(source / name, error)) || !fs::copy_file(source / name, target, error)) {
      return glacier::trFormat("Could not copy language {}", code);
    }

    auto entry = Json::object();
    if (language.contains("description")) {
      entry.emplace("description", Json(language.at("description")));
    }

    entry.emplace("directory", "./" + name);
    entries.emplace(code, std::move(entry));
  }

  manifest.emplace("locales", std::move(entries));
  std::ofstream stream(output / extensionFiles::LOCALES, std::ios::binary);
  stream << manifest;
  stream.close();
  return stream.good() ? std::string{} : glacier::tr("Could not write the language catalog");
}

std::string stageGame(const fs::path& root, const fs::path& stage, const fs::path& entry) {
  std::error_code error;
  const auto copy = [&](const fs::path& file, const fs::path& target) {
    return fs::is_regular_file(fs::symlink_status(file, error)) && fs::copy_file(file, target, error);
  };

  for (const auto* name : {"index.html", "credits.txt"}) {
    const auto file = root / name;
    if ((file.extension() == ".html" || fs::exists(file, error)) && !copy(file, stage / name)) {
      return glacier::trFormat("Could not copy {}", file.string());
    }
  }

  for (const auto* name : {"locales", "js", "css", "fonts", "icon", "data", "effects", "img", "audio", "movies"}) {
    const auto folder = root / name;
    const auto status = fs::symlink_status(folder, error);
    if (status.type() == fs::file_type::not_found) {
      continue;
    }

    if (!fs::is_directory(status) || !fs::create_directory(stage / name, error)) {
      return glacier::trFormat("Could not export {}", folder.string());
    }

    if (std::string_view(name) == "locales" && fs::is_regular_file(fs::symlink_status(folder / extensionFiles::LOCALES, error))) {
      const auto failure = packLocales(folder, stage / name);
      if (!failure.empty()) {
        return failure;
      }

      continue;
    }

    for (fs::recursive_directory_iterator it(folder, error); !error && it != fs::recursive_directory_iterator{}; it.increment(error)) {
      const auto& file = it->path();
      const auto relative = file.lexically_relative(root);
      const auto target = stage / relative;
      if (file.filename().string().starts_with('.') || file.extension() == ".bak" || (std::string_view(name) == "js" && file.extension() == ".zip")) {
        it.disable_recursion_pending();
        continue;
      }

      if (fs::is_directory(it->symlink_status(error))) {
        fs::create_directory(target, error);
      } else if (!copy(!entry.empty() && relative == "js/main.js" ? entry : file, target)) {
        return glacier::trFormat("Could not copy {}", file.string());
      }
    }

    if (error) {
      return glacier::trFormat("Could not export {}", folder.string());
    }
  }

  return {};
}
} // namespace

std::string exportWeb(const fs::path& source, const fs::path& destination, const fs::path& entry) {
  std::error_code error;
  const auto path = fs::canonical(source, error);
  if (error || (!fs::is_directory(path, error) && !ProjectFiles::readVersion(path))) {
    return glacier::tr("Select an MV or MZ project");
  }

  const auto root = fs::is_directory(path, error) ? path : path.parent_path();
  if (!fs::is_regular_file(root / "data" / rpgm::files::SYSTEM, error) || !fs::is_regular_file(root / "js/main.js", error)) {
    return glacier::tr("Missing system data or game startup script");
  }

  const auto target = fs::absolute(destination, error).lexically_normal();
  if (error || target.empty() || fs::symlink_status(target, error).type() != fs::file_type::not_found) {
    return glacier::tr("Choose a new web export directory");
  }

  const auto parent = fs::canonical(target.parent_path(), error);
  if (error || std::ranges::mismatch(root, parent).in1 == root.end()) {
    return glacier::tr("Choose an existing parent directory outside the project");
  }

  auto stage = target;
  stage += ".partial";
  if (!fs::create_directory(stage, error)) {
    return glacier::trFormat("Could not create {}", stage.string());
  }

  auto failure = stageGame(root, stage, entry);
  if (failure.empty()) {
    fs::rename(stage, target, error);
    if (!error) {
      return {};
    }

    failure = glacier::trFormat("Could not publish {}", target.string());
  }

  fs::remove_all(stage, error);
  return failure;
}
} // namespace editor
