#include "Database/PluginHeader.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <sstream>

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
  if (error != std::errc{} || end == text.data()) {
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
    std::string opening = trimmed(comment.substr(0, lineEnd));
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
      view = first == std::string_view::npos ? std::string_view{} : view.substr(first);
      if (view.starts_with('*')) {
        view.remove_prefix(1);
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
    const std::string stripped = trimmed(line);
    if (stripped.starts_with('@')) {
      const std::size_t space = stripped.find_first_of(" \t");
      result.emplace_back(stripped.substr(1, space == std::string::npos ? std::string::npos : space - 1),
                          space == std::string::npos ? std::string{} : trimmed(std::string_view(stripped).substr(space)));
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
    parameter.decimals = static_cast<int>(number(value).value_or(0));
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

// The block in the project's language, else the unmarked one ("/*:"), else English ("/*:en"), else the first
const Block* pick(const std::vector<const Block*>& blocks, const std::string_view locale) {
  const auto withLanguage = [&](const auto& matches) -> const Block* {
    const auto it = std::ranges::find_if(blocks, matches);
    return it == blocks.end() ? nullptr : *it;
  };

  if (const Block* block = withLanguage([&](const Block* b) {
        return b->language.size() >= 2 && locale.starts_with(b->language);
      })) {
    return block;
  }

  if (const Block* block = withLanguage([](const Block* b) {
        return b->language.empty();
      })) {
    return block;
  }

  if (const Block* block = withLanguage([](const Block* b) {
        return b->language == "en";
      })) {
    return block;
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
      header.structs[name] = structParameters(block->text);
    }
  }

  const Block* block = pick(main, locale);
  if (!block) {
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
    } else if (tag == "param") {
      command = nullptr;
      parameter = &header.parameters.emplace_back(PluginHeaderParameter{.name = value});
    } else if (tag == "command") {
      parameter = nullptr;
      command = &header.commands.emplace_back(PluginHeaderCommand{.name = value});
    } else if (tag == "arg") {
      if (command) {
        parameter = &command->arguments.emplace_back(PluginHeaderParameter{.name = value});
      }
    } else if (parameter) {
      setParameterTag(*parameter, tag, value);
    } else if (command && tag == "text") {
      command->text = value;
    } else if (command && tag == "desc") {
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
  const auto it = std::ranges::find_if(commands, [&](const PluginHeaderCommand& c) {
    return c.name == name;
  });

  return it == commands.end() ? nullptr : &*it;
}
