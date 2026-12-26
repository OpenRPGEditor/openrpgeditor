#include "Editor/Project/PluginPreview.hpp"

#include "Database/Plugins.hpp"
#include "Editor/Project/FilenameNormalizer.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace editor {
namespace {
namespace fs = std::filesystem;
constexpr std::string_view SPACE = " \t\r\n";

void skipSpace(std::string_view& text) {
  const auto first = text.find_first_not_of(SPACE);
  text = first == std::string_view::npos ? std::string_view{} : text.substr(first);
}

bool matchToken(std::string_view& text, std::string_view token) {
  skipSpace(text);
  if (!text.starts_with(token)) {
    return false;
  }

  text.remove_prefix(token.size());
  return true;
}

std::string_view stripHeader(std::string_view source) {
  if (source.starts_with("\xef\xbb\xbf")) {
    source.remove_prefix(3);
  }

  while (matchToken(source, "//")) {
    const auto end = source.find_first_of("\r\n");
    if (end == std::string_view::npos) {
      return {};
    }

    source.remove_prefix(end);
  }

  return source;
}

std::optional<int> literalShift(std::string_view source) {
  for (const auto* part : {"Game_CharacterBase", ".", "prototype", ".", "shiftY", "=", "function", "(", ")", "{", "return"}) {
    if (!matchToken(source, part)) {
      return {};
    }
  }

  // A line break immediately after return triggers automatic semicolon insertion.
  const auto first = source.find_first_not_of(" \t");
  if (first == std::string_view::npos || source.at(first) == '\r' || source.at(first) == '\n' || first == 0) {
    return {};
  }

  const bool split = matchToken(source, "this");
  if (split) {
    for (const auto* part : {".", "isObjectCharacter", "(", ")", "?", "0", ":"}) {
      if (!matchToken(source, part)) {
        return {};
      }
    }
  }

  skipSpace(source);
  if (source.empty()) {
    return {};
  }

  int offset{};
  const auto [end, status] = std::from_chars(source.data(), source.data() + source.size(), offset);
  if (status != std::errc{} || offset < 0 || offset > 255 || (!split && offset != 0)) {
    return {};
  }

  source.remove_prefix(static_cast<std::size_t>(end - source.data()));
  matchToken(source, ";");
  if (!matchToken(source, "}")) {
    return {};
  }

  matchToken(source, ";");
  skipSpace(source);
  return source.empty() ? std::optional{offset} : std::nullopt;
}

} // namespace

std::optional<int> previewCharacterShift(const Plugins& plugins, const fs::path& project) {
  if (!plugins.valid() || !std::ranges::any_of(plugins.plugins, [](const Plugin& plugin) {
        return plugin.status && plugin.name == "PixelShift";
      })) {
    return {};
  }

  const auto file = FilenameNormalizer::resolve(project, "js/plugins/PixelShift.js");
  if (file.empty()) {
    return {};
  }

  std::ifstream input(project / file, std::ios::binary | std::ios::ate);
  const std::streamoff size = input.tellg();
  if (size <= 0 || size > 4096) {
    return {};
  }

  std::string bytes(static_cast<std::size_t>(size), '\0');
  if (!input.seekg(0).read(bytes.data(), size) || input.peek() != std::char_traits<char>::eof() || input.bad()) {
    return {};
  }

  return literalShift(stripHeader(bytes));
}
} // namespace editor
