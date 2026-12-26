#include "Editor/Project/ProjectFonts.hpp"
#include "glacier/core/CssLexer.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>

namespace editor {
namespace {
namespace fs = std::filesystem;
constexpr std::string_view ALIAS_PREFIX = "@ore-project-font/";

std::string utf8(const fs::path& path) {
  const auto bytes = path.generic_u8string();
  return {bytes.begin(), bytes.end()};
}

std::string lower(std::string_view text) {
  std::string result(text);
  for (auto& c : result) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }

  return result;
}

// MV resolves URLs relative to fonts/gamefont.css. Only local font sources
// are relevant, in declaration order, including quoted names with spaces.
void readStylesheet(const fs::path& path, std::vector<std::string>& files) {
  std::error_code ec;
  if (!fs::is_regular_file(fs::symlink_status(path, ec)) || fs::file_size(path, ec) > 1024 * 1024) {
    return;
  }

  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    return;
  }

  const std::string css(std::istreambuf_iterator<char>{stream}, {});
  glacier::CssLexer lexer(css);
  using enum glacier::CssKind;
  bool source = false;
  for (auto token = lexer.next(); token.kind != End && token.kind != Invalid; token = lexer.next()) {
    if (token.kind == Semicolon || token.kind == CloseBrace) {
      source = false;
    }

    if (token.kind != Identifier) {
      continue;
    }

    const auto key = lower(token.text);
    if (key == "src") {
      source = lexer.next().kind == Colon;
      continue;
    }

    if (!source || key != "url" || lexer.next().kind != OpenParen) {
      continue;
    }

    const auto begin = lexer.next();
    if (begin.kind == End || begin.kind == Invalid) {
      break;
    }

    if (begin.kind == CloseParen) {
      continue;
    }

    if (begin.kind == String) {
      if (lexer.next().kind == CloseParen) {
        files.emplace_back(begin.text.substr(1, begin.text.size() - 2));
      }

      continue;
    }

    auto last = begin;
    auto next = lexer.next();
    while (next.kind != CloseParen && next.kind != End && next.kind != Invalid) {
      last = next;
      next = lexer.next();
    }

    if (next.kind == CloseParen) {
      files.push_back(css.substr(begin.offset, last.offset + last.text.size() - begin.offset));
    }
  }
}

bool supported(const fs::path& path) {
  const auto extension = lower(utf8(path.extension()));
  return extension == ".ttf" || extension == ".ttc" || extension == ".otf" || extension == ".otc" || extension == ".woff" || extension == ".woff2";
}
} // namespace

bool ProjectFonts::isAlias(std::string_view family) {
  return family.starts_with(ALIAS_PREFIX);
}

ProjectFonts::~ProjectFonts() {
  clear();
}

void ProjectFonts::setProject(const fs::path& root, const nlohmann::ordered_json& system) {
  clear();
  m_root = root;
  m_declared.clear();
  const auto advanced = system.find("advanced");
  if (advanced != system.end()) {
    for (const auto key : {"mainFontFilename", "numberFontFilename"}) {
      const auto filename = advanced->find(key);
      if (filename != advanced->end() && filename->is_string() && !filename->get_ref<const std::string&>().empty()) {
        m_declared.push_back(filename->get<std::string>());
      }
    }
  }

  if (m_enabled) {
    load();
  }
}

void ProjectFonts::setEnabled(bool enabled) {
  if (m_enabled == enabled) {
    return;
  }

  m_enabled = enabled;
  if (enabled) {
    load();
  } else {
    clear();
  }
}

void ProjectFonts::clear() {
  for (const auto& alias : m_aliases) {
    m_fonts.removeFamily(alias);
  }

  m_aliases.clear();
}

void ProjectFonts::load() {
  if (m_root.empty()) {
    return;
  }

  if (!loadFiles()) {
    m_diagnostics.warning("{}", glacier::trFormat("Could not load project fonts from {}. Missing characters will use the editor’s fallback fonts.", utf8(m_root / "fonts")));
  }
}

bool ProjectFonts::loadFiles() {
  std::error_code ec;
  const auto root = fs::canonical(m_root, ec);
  if (ec) {
    return false;
  }

  const auto dir = root / "fonts";
  if (!fs::is_directory(fs::symlink_status(dir, ec))) {
    return false;
  }

  auto sources = m_declared;
  readStylesheet(dir / "gamefont.css", sources);

  std::set<fs::path> seen;
  size_t id = 0;
  const auto add = [&](const fs::path& candidate) {
    if (!supported(candidate)) {
      return;
    }

    std::error_code error;
    const auto file = fs::canonical(candidate, error);
    if (error) {
      return;
    }

    const auto relative = file.lexically_relative(dir);
    if (relative.empty() || *relative.begin() == ".." || !fs::is_regular_file(file, error) || !seen.insert(file).second) {
      return;
    }

    std::string alias;
    do {
      alias = std::string(ALIAS_PREFIX) + std::to_string(++id);
    } while (m_fonts.findFont(alias));
    if (m_fonts.registerFont({.family = alias, .assetPath = utf8(file)})) {
      m_aliases.push_back(std::move(alias));
    }
  };

  for (const auto& name : sources) {
    if (name.empty() || name.front() == '/' || name.find_first_of(":\\") != name.npos || name.contains('\0')) {
      continue;
    }

    const fs::path path(std::u8string(name.begin(), name.end()));
    if (std::ranges::find(path, "..") == path.end()) {
      add(dir / path);
    }
  }

  // Projects with plugin-managed fonts may not declare any engine fonts.
  if (sources.empty()) {
    std::vector<fs::path> candidates;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
      if (supported(it->path())) {
        candidates.push_back(it->path());
      }
    }

    std::ranges::sort(candidates);
    for (const auto& path : candidates) {
      add(path);
    }
  }

  if (m_aliases.empty()) {
    return false;
  }

  auto families = m_fonts.fallbackFamilies();
  const auto insert = std::ranges::find_if(families, [](const auto& family) {
    return family != "Noto Sans" && family != "Noto Sans Arabic" && family != "Noto Sans Sinhala";
  });

  families.insert(insert, m_aliases.begin(), m_aliases.end());
  if (!m_fonts.setFallbackFamilies(std::move(families))) {
    clear();
    return false;
  }

  return true;
}
} // namespace editor
