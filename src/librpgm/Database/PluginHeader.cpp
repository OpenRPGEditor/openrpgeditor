#include "Database/PluginHeader.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
std::string trimmed(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }

  const auto last = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(first, last - first + 1));
}

std::optional<double> number(const std::string& text) {
  double value = 0.0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value)) {
    return std::nullopt;
  }

  return value;
}

// A comment block: the language and struct name in its opening ("/*:ja", "/*~struct~Name:"), and its text
struct Block {
  std::string structName;
  std::string language;
  std::string text;
};

std::vector<Block> commentBlocks(const std::string_view source) {
  std::vector<Block> blocks;
  std::size_t position = 0;
  while ((position = source.find("/*", position)) != std::string_view::npos) {
    const std::size_t end = source.find("*/", position + 2);
    if (end == std::string_view::npos) {
      break;
    }

    const std::string_view comment = source.substr(position + 2, end - position - 2);
    position = end + 2;
    // The opening runs to the end of its line: ":", ":ja", "~struct~Name:" or "~struct~Name:ja"
    const std::size_t lineEnd = std::min(comment.find('\n'), comment.size());
    const std::string opening = trimmed(comment.substr(0, lineEnd));
    Block block;
    if (opening.starts_with("~struct~")) {
      const std::size_t colon = opening.find(':');
      if (colon == std::string::npos) {
        continue;
      }

      block.structName = opening.substr(8, colon - 8);
      block.language = opening.substr(colon + 1);
    } else if (opening.starts_with(':')) {
      block.language = opening.substr(1);
    } else {
      continue;
    }

    // Each line without its leading " * "
    std::istringstream lines{std::string(comment.substr(lineEnd))};
    std::string line;
    while (std::getline(lines, line)) {
      std::string_view view = line;
      const auto first = view.find_first_not_of(" \t");
      if (first != std::string_view::npos && view.at(first) == '*') {
        view.remove_prefix(first + 1);
        if (view.starts_with(' ')) {
          view.remove_prefix(1);
        }
      }

      if (!view.empty() && view.back() == '\r') {
        view.remove_suffix(1);
      }

      block.text += view;
      block.text += '\n';
    }

    blocks.push_back(std::move(block));
  }

  return blocks;
}

// A block's tags: each @name and the text after it, up to the next tag at the start of a line
std::vector<std::pair<std::string, std::string>> tags(const std::string& text) {
  std::vector<std::pair<std::string, std::string>> result;
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    std::string_view content = line;
    const auto start = content.find_first_not_of(" \t");
    if (start != std::string_view::npos && content.at(start) == '@') {
      content.remove_prefix(start + 1);
      // Help text sometimes starts with a divider directly after the tag.
      constexpr std::string_view letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
      const auto end = content.find_first_not_of(letters);
      const auto tag = content.substr(0, end);
      content.remove_prefix(tag.size());
      const auto first = content.find_first_not_of(" \t");
      result.emplace_back(tag, first == std::string_view::npos ? std::string_view{} : content.substr(first));
    } else if (!result.empty()) {
      // Continues the tag before it, as @help and @desc do
      result.back().second += '\n';
      result.back().second += line;
    }
  }

  for (auto& [tag, value] : result) {
    value = tag == "help" ? value : trimmed(value);
  }

  return result;
}

// Sets a parameter's tag, returning false if it isn't one
bool setParameterTag(PluginHeaderParameter& parameter, const std::string& tag, const std::string& value) {
  if (tag == "text") {
    parameter.text = value;
  } else if (tag == "desc") {
    parameter.description = value;
  } else if (tag == "type") {
    parameter.type = value;
  } else if (tag == "default") {
    parameter.defaultValue = value;
  } else if (tag == "min") {
    parameter.min = number(value);
  } else if (tag == "max") {
    parameter.max = number(value);
  } else if (tag == "decimals") {
    int digits{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), digits);
    parameter.decimals = error == std::errc{} && end == value.data() + value.size() && digits >= 0 ? digits : 0;
  } else if (tag == "dir") {
    parameter.dir = value;
  } else if (tag == "on") {
    parameter.on = value;
  } else if (tag == "off") {
    parameter.off = value;
  } else if (tag == "option") {
    parameter.options.emplace_back(value, value);
  } else if (tag == "value") {
    if (!parameter.options.empty()) {
      parameter.options.back().second = value;
    }
  } else if (tag == "parent") {
    parameter.parent = value;
  } else if (tag == "require") {
    parameter.require = value == "1" || value == "true";
  } else {
    return false;
  }

  return true;
}

std::vector<PluginHeaderParameter> structParameters(const std::string& text) {
  std::vector<PluginHeaderParameter> parameters;
  for (const auto& [tag, value] : tags(text)) {
    if (tag == "param") {
      parameters.push_back({.name = value});
    } else if (!parameters.empty()) {
      setParameterTag(parameters.back(), tag, value);
    }
  }

  return parameters;
}

// System locales use underscores and localized plugin headers may use dashes.
std::string languageKey(std::string_view locale) {
  std::string key(locale);
  for (auto& letter : key) {
    if (letter == '_') {
      letter = '-';
    } else if (letter >= 'A' && letter <= 'Z') {
      letter = static_cast<char>(letter - 'A' + 'a');
    }
  }

  return key;
}

const Block* pick(const std::vector<const Block*>& blocks, std::string_view locale) {
  const auto find = [&](std::string_view key) -> const Block* {
    const auto match = std::ranges::find_if(blocks, [&](const Block* block) {
      return languageKey(block->language) == key;
    });

    return match == blocks.end() ? nullptr : *match;
  };

  auto key = languageKey(locale);
  while (!key.empty()) {
    if (const auto* match = find(key)) {
      return match;
    }

    const auto dash = key.rfind('-');
    if (dash == std::string::npos) {
      break;
    }

    key.resize(dash);
  }

  if (const auto* fallback = find("")) {
    return fallback;
  }

  if (const auto* english = find("en")) {
    return english;
  }

  return blocks.empty() ? nullptr : blocks.front();
}
} // namespace

std::string PluginHeaderParameter::baseType() const {
  return isList() ? type.substr(0, type.size() - 2) : type;
}

std::string PluginHeaderParameter::structName() const {
  const std::string base = baseType();
  if (base.starts_with("struct<") && base.ends_with('>')) {
    return base.substr(7, base.size() - 8);
  }

  return {};
}

PluginHeader PluginHeader::parse(const std::string_view source, const std::string_view locale) {
  const std::vector<Block> blocks = commentBlocks(source);
  PluginHeader header;

  std::vector<const Block*> main;
  std::map<std::string, std::vector<const Block*>> structs;
  for (const Block& block : blocks) {
    if (block.structName.empty()) {
      main.push_back(&block);
    } else {
      structs[block.structName].push_back(&block);
    }
  }

  for (const auto& [name, candidates] : structs) {
    if (const Block* block = pick(candidates, locale)) {
      header.structs.emplace(name, structParameters(block->text));
    }
  }

  const Block* block = pick(main, locale);
  if (block == nullptr) {
    return header;
  }

  // Tags after @param describe that parameter, and after @command, the command until its first @arg
  PluginHeaderParameter* parameter = nullptr;
  PluginHeaderCommand* command = nullptr;
  for (const auto& [tag, value] : tags(block->text)) {
    if (tag == "target") {
      header.target = value;
    } else if (tag == "plugindesc") {
      header.description = value;
    } else if (tag == "author") {
      header.author = value;
    } else if (tag == "url") {
      header.url = value;
    } else if (tag == "help") {
      header.help = value;
    } else if (tag == "base") {
      header.basePlugins.push_back(value);
    } else if (tag == "orderAfter") {
      header.orderAfter.push_back(value);
    } else if (tag == "orderBefore") {
      header.orderBefore.push_back(value);
    } else if (tag == "requiredAssets") {
      header.requiredAssets.push_back(value);
    } else if (tag == "noteParam") {
      parameter = nullptr;
      command = nullptr;
      header.noteParameters.emplace_back().name = value;
    } else if (tag == "noteDir" && !header.noteParameters.empty()) {
      header.noteParameters.back().dir = value;
    } else if (tag == "noteType" && !header.noteParameters.empty()) {
      header.noteParameters.back().type = value;
    } else if (tag == "noteData" && !header.noteParameters.empty()) {
      header.noteParameters.back().data = value;
    } else if (tag == "noteRequire" && !header.noteParameters.empty()) {
      header.noteParameters.back().require = value == "1" || value == "true";
    } else if (tag == "param") {
      command = nullptr;
      parameter = &header.parameters.emplace_back(PluginHeaderParameter{.name = value});
    } else if (tag == "command") {
      parameter = nullptr;
      command = &header.commands.emplace_back(PluginHeaderCommand{.name = value});
    } else if (tag == "arg") {
      if (command != nullptr) {
        parameter = &command->arguments.emplace_back(PluginHeaderParameter{.name = value});
      }
    } else if (parameter != nullptr) {
      setParameterTag(*parameter, tag, value);
    } else if (command != nullptr && tag == "text") {
      command->text = value;
    } else if (command != nullptr && tag == "desc") {
      command->description = value;
    }
  }

  return header;
}

std::optional<PluginHeader> PluginHeader::load(const std::filesystem::path& file, const std::string_view locale) {
  std::ifstream stream(file, std::ios::binary);
  if (!stream) {
    return std::nullopt;
  }

  const std::string source((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
  return parse(source, locale);
}

const PluginHeaderCommand* PluginHeader::command(const std::string_view name) const {
  const auto it = std::ranges::find_if(commands, [&](const PluginHeaderCommand& command) {
    return command.name == name;
  });

  return it == commands.end() ? nullptr : &*it;
}
