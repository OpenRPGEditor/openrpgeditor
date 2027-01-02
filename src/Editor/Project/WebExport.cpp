#include "Editor/Project/WebExport.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/ProjectFiles.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iostream>
#ifdef _WIN32
#include <cstdio>
#include <io.h>
#else
#include <unistd.h>
#endif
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

std::string resolveProject(const fs::path& source, fs::path& root) {
  std::error_code error;
  const auto path = fs::canonical(source, error);
  if (error || (!fs::is_directory(path, error) && !ProjectFiles::readVersion(path))) {
    return glacier::tr("Select an MV or MZ project");
  }

  root = fs::is_directory(path, error) ? path : path.parent_path();
  if (!fs::is_regular_file(root / "data" / rpgm::files::SYSTEM, error) || !fs::is_regular_file(root / "js/main.js", error)) {
    return glacier::tr("Missing system data or game startup script");
  }

  return {};
}

bool terminalInput() {
#ifdef _WIN32
  return _isatty(_fileno(stdin)) != 0;
#else
  return isatty(STDIN_FILENO) != 0;
#endif
}

std::string_view trim(std::string_view line) {
  constexpr std::string_view spaces = " \t\r";
  const auto first = line.find_first_not_of(spaces);
  if (first == std::string_view::npos) {
    return {};
  }

  return line.substr(first, line.find_last_not_of(spaces) - first + 1);
}

class DeploymentSession {
public:
  std::string selectProject(const fs::path& path) {
    m_root.clear();
    m_entry.clear();
    fs::path root;
    const auto error = resolveProject(path, root);
    if (error.empty()) {
      m_root = std::move(root);
    }

    return error;
  }

  std::string setEntry(const fs::path& entry) {
    m_entry = entry;
    std::error_code error;
    if (!entry.empty() && !fs::is_regular_file(fs::symlink_status(entry, error))) {
      return glacier::tr("Select an existing web entry file");
    }

    return {};
  }

  std::string execute(std::string_view command, std::string_view arg, Json& reply) {
    if (command == "project") {
      return selectProject(arg);
    }

    if (command == "entry") {
      return setEntry(arg);
    }

    if (command == "export-web") {
      if (m_root.empty() || arg.empty()) {
        return glacier::tr("Select a project and specify an export directory");
      }

      return exportWeb(m_root, arg, m_entry);
    }

    if (!arg.empty()) {
      return glacier::tr("Unexpected argument");
    }

    if (command == "status") {
      reply.emplace("project", Json(m_root.string()));
      reply.emplace("entry", Json(m_entry.string()));
    } else if (command == "help") {
      reply.emplace("commands", Json::array({"project PATH", "entry [FILE]", "export-web DIR", "status", "help", "quit"}));
    } else if (command != "quit" && command != "exit") {
      return glacier::tr("Unknown deployment command");
    }

    return {};
  }

private:
  fs::path m_root;
  fs::path m_entry;
};
} // namespace

int runDeploymentSession(const fs::path& project, const fs::path& entry) {
  DeploymentSession session;
  auto failure = project.empty() ? std::string{} : session.selectProject(project);
  if (failure.empty() && !entry.empty()) {
    failure = session.setEntry(entry);
  }

  if (!failure.empty()) {
    std::cerr << failure << '\n';
    return 1;
  }

  const bool prompt = terminalInput();
  bool failed = false;
  std::string line;
  for (;;) {
    if (prompt) {
      std::cerr << "ore> " << std::flush;
    }

    if (!std::getline(std::cin, line)) {
      break;
    }

    const auto input = trim(line);
    if (input.empty() || input.starts_with('#')) {
      continue;
    }

    const auto command = input.substr(0, input.find_first_of(" \t"));
    auto arg = trim(input.substr(command.size()));
    if (arg.size() >= 2 && arg.front() == '"' && arg.back() == '"') {
      arg = arg.substr(1, arg.size() - 2);
    }

    Json reply{{"command", command}};
    failure = session.execute(command, arg, reply);
    reply.emplace("ok", Json(failure.empty()));
    if (!failure.empty()) {
      failed = true;
      reply.emplace("error", Json(failure));
    }

    std::cout << reply.dump(-1, ' ', false, Json::error_handler_t::replace) << '\n' << std::flush;
    if (!std::cout || (failure.empty() && (command == "quit" || command == "exit"))) {
      break;
    }
  }

  return failed || std::cin.bad() || !std::cout ? 1 : 0;
}

std::string exportWeb(const fs::path& source, const fs::path& destination, const fs::path& entry) {
  fs::path root;
  auto problem = resolveProject(source, root);
  if (!problem.empty()) {
    return problem;
  }

  std::error_code error;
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
