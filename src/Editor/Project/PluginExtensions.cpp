#include "Editor/Project/PluginExtensions.hpp"

#include "Database/PluginHeader.hpp"
#include "Database/Plugins.hpp"
#include "Editor/Project/FilenameNormalizer.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Suffixes = std::set<std::string>;
constexpr std::string_view SPACE = " \t\r\n";
constexpr std::size_t MAX_SCRIPT_BYTES = 16 * 1024 * 1024;

bool letter(char ch) {
  return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

bool digit(char ch) {
  return ch >= '0' && ch <= '9';
}

bool identifier(char ch) {
  return letter(ch) || digit(ch) || ch == '_' || ch == '$';
}

void suggest(Suffixes& result, std::string_view path) {
  if (path.empty() || path.starts_with('/') || path.contains("..") || path.find_first_of(":?#\\\r\n") != path.npos || path.contains('\0')) {
    return;
  }

  const auto dot = path.rfind('.');
  if (dot == path.npos || dot + 1 == path.size()) {
    return;
  }

  const auto suffix = path.substr(dot + 1);
  if (!letter(suffix.front()) || !std::ranges::all_of(suffix, [](char ch) {
        return letter(ch) || digit(ch) || ch == '_' || ch == '-';
      })) {
    return;
  }

  std::string extension{"."};
  for (const auto ch : suffix) {
    extension += ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch;
  }

  result.insert(std::move(extension));
}

void parameterValue(Suffixes& result, const PluginHeaderParameter& parameter, std::string_view value) {
  if (!parameter.isList()) {
    suggest(result, value);
    return;
  }

  const auto entries = nlohmann::ordered_json::parse(value, nullptr, false);
  if (entries.is_array()) {
    for (const auto& entry : entries) {
      if (entry.is_string()) {
        suggest(result, entry.get_ref<const std::string&>());
      }
    }
  }
}

void metadata(Suffixes& result, const Plugin& plugin, std::string_view block) {
  const auto header = PluginHeader::parse(block);
  const auto defaults = [&](const auto& fields) {
    for (const auto& field : fields) {
      if (field.baseType() == "file") {
        parameterValue(result, field, field.defaultValue);
      }
    }
  };
  defaults(header.parameters);
  for (const auto& command : header.commands) {
    defaults(command.arguments);
  }

  for (const auto& entry : header.structs) {
    defaults(entry.second);
  }

  for (const auto& field : header.parameters) {
    if (field.baseType() == "file") {
      const auto found = std::ranges::find_if(plugin.parameters, [&](const auto& item) {
        return item.first == field.name;
      });
      if (found != plugin.parameters.end()) {
        parameterValue(result, field, found->second);
      }
    }
  }

  // RPG Maker's deployment tags can name a file outside a parameter.
  while (!block.empty()) {
    const auto end = block.find('\n');
    auto line = block.substr(0, end);
    block.remove_prefix(end == block.npos ? block.size() : end + 1);
    const auto start = line.find_first_not_of(" *\t");
    if (start == line.npos) {
      continue;
    }

    line.remove_prefix(start);
    constexpr std::string_view tag = "@requiredAssets";
    if (!line.starts_with(tag) || line.size() <= tag.size() || !SPACE.contains(line.at(tag.size()))) {
      continue;
    }

    line.remove_prefix(tag.size());
    const auto first = line.find_first_not_of(SPACE);
    if (first != line.npos) {
      suggest(result, line.substr(first, line.find_last_not_of(SPACE) - first + 1));
    }
  }
}

// A declaration, a property access or a random string is not evidence that
// a plugin reads that file. Restrict recognition to path arguments.
bool pathArgument(std::string_view call, std::size_t index, bool last) {
  if (call == "ImageManager.loadBitmap" || call == "AudioManager.createBuffer" || call == "DataManager.loadDataFile" || call == "FontManager.load" || call == "xhr.open" || call == "request.open") {
    return index == 1;
  }

  if (call == "loader.add" || call == "PIXI.loader.add" || call == "PIXI.Loader.shared.add") {
    return index == 1 || (index == 0 && last);
  }

  return index == 0 && (call == "fetch" || call == "Bitmap.load" || call == "ImageManager.loadBitmapFromUrl" || call == "Graphics.playVideo" || call == "Video.play" || call == "WebAudio" ||
                        call == "PIXI.Texture.from" || call == "PIXI.Texture.fromImage" || call == "PIXI.Sprite.from" || call == "PIXI.Assets.load" || call == "fs.readFile" ||
                        call == "fs.readFileSync" || call == "fs.promises.readFile" || call == "Audio" || call == "EffectManager.load");
}

struct Argument {
  std::string_view call;
  std::size_t index{};
  std::string_view literal;
  bool remote{};

  void submit(Suffixes& result, bool last) const {
    if (!remote && pathArgument(call, index, last)) {
      suggest(result, literal);
    }
  }
};

std::string_view quoted(std::string_view& source, char quote) {
  const auto text = source;
  bool escaped = false;
  while (!source.empty()) {
    const char next = source.front();
    source.remove_prefix(1);
    if (next == '\\' && !source.empty()) {
      escaped = true;
      source.remove_prefix(1);
    } else if (next == quote) {
      return escaped ? std::string_view{} : text.substr(0, text.size() - source.size() - 1);
    } else if (next == '\n' && quote != '`') {
      break;
    }
  }

  return {};
}

void scanScript(Suffixes& result, const Plugin& plugin, std::string_view source) {
  std::vector<Argument> scope(1);
  std::string_view callee;
  bool expression = true;
  while (!source.empty()) {
    const char next = source.front();
    if (SPACE.contains(next)) {
      source.remove_prefix(1);
      continue;
    }

    if (source.starts_with("//")) {
      source.remove_prefix(std::min(source.size(), source.find_first_of("\r\n")));
      continue;
    }

    if (source.starts_with("/*")) {
      const auto end = source.find("*/", 2);
      if (end == source.npos) {
        return;
      }

      if (source.starts_with("/*:") || source.starts_with("/*~struct~")) {
        metadata(result, plugin, source.substr(0, end + 2));
      }

      source.remove_prefix(end + 2);
      continue;
    }

    auto& argument = scope.back();
    if (next == ')' || next == ']' || next == '}' || next == ',') {
      argument.submit(result, next == ')');
      if (next == ',') {
        const bool remoteFolder = argument.remote && (argument.call == "ImageManager.loadBitmap" || argument.call == "AudioManager.createBuffer");
        argument = {argument.call, argument.index + 1, {}, remoteFolder};
      } else if (scope.size() > 1) {
        scope.pop_back();
      }

      callee = {};
      source.remove_prefix(1);
      expression = next == ',';
      continue;
    }

    argument.literal = {};
    if (identifier(next)) {
      const auto token = source;
      while (!source.empty() && (identifier(source.front()) || source.front() == '.')) {
        source.remove_prefix(1);
      }

      callee = token.substr(0, token.size() - source.size());
      expression = callee == "return" || callee == "throw";
      continue;
    }

    source.remove_prefix(1);
    if (next == '(' || next == '[' || next == '{') {
      scope.push_back({next == '(' ? callee : std::string_view{}});
      expression = true;
    } else if (next == '\'' || next == '"' || next == '`') {
      const auto text = quoted(source, next);
      argument.literal = text;
      argument.remote = argument.remote || text.contains(':') || text.starts_with("//");
      expression = false;
    } else if (next == '/' && expression) {
      quoted(source, '/');
      expression = false;
    } else {
      expression = true;
    }

    callee = {};
  }
}

bool readable(const fs::path& file) {
  std::error_code error;
  return fs::hard_link_count(file, error) == 1 && !error && fs::file_size(file, error) <= MAX_SCRIPT_BYTES && !error;
}
} // namespace

std::vector<PluginExtensions::Candidate> PluginExtensions::scan(const fs::path& projectRoot) {
  std::vector<Candidate> candidates;
  std::error_code error;
  if (!fs::is_directory(fs::symlink_status(projectRoot, error)) || error) {
    return candidates;
  }

  const auto manifest = FilenameNormalizer::resolve(projectRoot, "js/plugins.js");
  const auto directory = FilenameNormalizer::resolve(projectRoot, "js/plugins", FilenameNormalizer::Kind::Directory);
  if (manifest.empty() || directory.empty() || !readable(projectRoot / manifest)) {
    return candidates;
  }

  const auto plugins = Plugins::load(projectRoot / manifest);
  if (plugins.plugins.empty()) {
    return candidates;
  }

  std::set<std::string> visited;
  for (const auto& plugin : plugins.plugins) {
    if (!plugin.status || plugin.name.empty() || !visited.insert(plugin.name).second) {
      continue;
    }

    const auto root = projectRoot / directory;
    const auto file = FilenameNormalizer::asset(root, plugin.name, ".js");
    const auto extension = FilenameNormalizer::text(file.extension());
    if (extension.size() != 3 || extension.at(0) != '.' || (extension.at(1) != 'J' && extension.at(1) != 'j') || (extension.at(2) != 'S' && extension.at(2) != 's') || !readable(root / file)) {
      continue;
    }

    std::ifstream input(root / file, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size <= 0 || size > static_cast<std::streamoff>(MAX_SCRIPT_BYTES)) {
      continue;
    }

    std::string source(static_cast<std::size_t>(size), '\0');
    if (!input.seekg(0).read(source.data(), static_cast<std::streamsize>(size))) {
      continue;
    }

    Suffixes result;
    scanScript(result, plugin, source);
    for (const auto& extension : result) {
      candidates.push_back({plugin.name, extension});
    }
  }

  return candidates;
}
} // namespace editor
