#include "Editor/Project/Git/GitPatch.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor::git {
namespace {
struct Hunk {
  size_t left{};
  size_t right{};
  size_t before{};
  size_t after{};

  [[nodiscard]] bool active() const {
    return before > 0 || after > 0;
  }
};

bool number(std::string_view& text, size_t& value) {
  const auto* start = text.data();
  const auto result = std::from_chars(start, start + text.size(), value);
  if (result.ec != std::errc{}) {
    return false;
  }

  text.remove_prefix(static_cast<size_t>(result.ptr - start));
  return true;
}

bool range(std::string_view& text, size_t& position, size_t& count) {
  if (!number(text, position)) {
    return false;
  }

  if (!text.starts_with(',')) {
    count = 1;
  } else {
    text.remove_prefix(1);
    if (!number(text, count)) {
      return false;
    }
  }

  return count == 0 || (position > 0 && count - 1 <= std::numeric_limits<size_t>::max() - position);
}

bool readHeader(std::string_view line, Hunk& lines) {
  constexpr std::string_view prefix = "@@ -";
  constexpr std::string_view separator = " +";
  line.remove_prefix(prefix.size());
  if (!range(line, lines.left, lines.before) || !line.starts_with(separator)) {
    return false;
  }

  line.remove_prefix(separator.size());
  return range(line, lines.right, lines.after) && line.starts_with(" @@");
}

// Git's default quoting escapes non-ASCII bytes as octal. Retain escaped
// controls so a file name cannot insert extra rows into the file list.
std::string pathName(std::string_view path, bool prefix = true) {
  path = path.substr(0, path.find_first_of("\t\n"));
  const bool quoted = path.size() >= 2 && path.starts_with('"') && path.ends_with('"');
  if (quoted) {
    path.remove_prefix(1);
    path.remove_suffix(1);
  }

  if (prefix && (path.starts_with("a/") || path.starts_with("b/"))) {
    path.remove_prefix(2);
  }

  std::string name;
  while (quoted && !path.empty()) {
    if (path.starts_with('\\') && path.size() >= 2) {
      if (path.at(1) == '\\' || path.at(1) == '"') {
        path.remove_prefix(1);
      } else if (path.size() >= 4) {
        const auto octal = path.substr(1, 3);
        unsigned char value{};
        const auto result = std::from_chars(octal.data(), octal.data() + octal.size(), value, 8);
        if (result.ec == std::errc{} && result.ptr == octal.data() + octal.size() && value >= 128) {
          name += static_cast<char>(value);
          path.remove_prefix(4);
          continue;
        }
      }
    }

    name += path.front();
    path.remove_prefix(1);
  }

  name += path;
  return name;
}

std::string headerPath(std::string_view paths) {
  // Mode-only and binary patches often omit --- and +++. Identical names
  // can themselves contain the separator " b/".
  paths = paths.substr(0, paths.find('\n'));
  const auto middle = paths.size() / 2;
  if (paths.size() % 2 == 1 && paths.at(middle) == ' ') {
    const auto first = paths.substr(0, middle);
    const auto second = paths.substr(middle + 1);
    if (pathName(first) == pathName(second)) {
      return pathName(second);
    }
  }

  auto split = paths.rfind(" \"b/");
  if (split == std::string_view::npos) {
    split = paths.rfind(" b/");
  }

  return pathName(split == std::string_view::npos ? paths : paths.substr(split + 1));
}

void metadata(GitPatch& patch, std::string_view text) {
  patch.hunks.clear();
  patch.baseBlob.clear();
  patch.left = text;
  patch.right = text;
  const auto count = static_cast<size_t>(std::ranges::count(text, '\n'));
  patch.leftLines.assign(text.empty() || text.ends_with('\n') ? count : count + 1, 0);
  patch.rightLines = patch.leftLines;
}

// A trailing no-newline marker belongs to the hunk but is absent from
// Git's counts. Measure the displayed ranges only after reading it.
void finishHunk(GitPatch& patch) {
  if (patch.hunks.empty()) {
    return;
  }

  auto& hunk = patch.hunks.back();
  hunk.left.length = patch.left.size() - hunk.left.start;
  hunk.left.lineCount = patch.leftLines.size() - hunk.left.firstLine;
  hunk.right.length = patch.right.size() - hunk.right.start;
  hunk.right.lineCount = patch.rightLines.size() - hunk.right.firstLine;
}

std::string_view oldBlob(std::string_view index) {
  constexpr std::size_t sha1Length = 40;
  constexpr std::size_t sha256Length = 64;
  const auto separator = index.find("..");
  if (separator != sha1Length && separator != sha256Length) {
    return {};
  }

  const auto id = index.substr(0, separator);
  if (id.find_first_not_of("0123456789abcdefABCDEF") != std::string_view::npos || id.find_first_not_of('0') == std::string_view::npos) {
    return {};
  }

  return id;
}

bool readFile(std::string_view rest, GitPatch& patch) {
  Hunk lines;
  char previous{};
  std::string details;
  constexpr std::string_view prefix = "diff --git ";
  while (!rest.empty()) {
    const auto newline = rest.find('\n');
    const auto line = rest.substr(0, newline == std::string_view::npos ? rest.size() : newline + 1);
    rest.remove_prefix(line.size());
    if (line.starts_with("\\ ") && previous != '\0') {
      // Git emits this marker after the affected line, outside the hunk counts.
      if (previous != '+') {
        patch.left += line;
        patch.leftLines.push_back(0);
      }

      if (previous != '-') {
        patch.right += line;
        patch.rightLines.push_back(0);
      }

      previous = {};
      continue;
    }

    if (!lines.active()) {
      previous = {};
      if (line.starts_with(prefix)) {
        patch.path = headerPath(line.substr(prefix.size()));
      } else if (line.starts_with("--- ") || line.starts_with("+++ ")) {
        const auto path = line.substr(4);
        if (path != "/dev/null\n" && path != "/dev/null") {
          patch.path = pathName(path);
        }
      } else if (line.starts_with("@@ -")) {
        if (!readHeader(line, lines)) {
          return false;
        }

        finishHunk(patch);
        auto& hunk = patch.hunks.emplace_back();
        hunk.header = line.substr(0, newline);
        hunk.left.start = patch.left.size();
        hunk.left.firstLine = patch.leftLines.size();
        hunk.right.start = patch.right.size();
        hunk.right.firstLine = patch.rightLines.size();
      } else if (line.starts_with("index ")) {
        if (patch.hunks.empty()) {
          patch.baseBlob = oldBlob(line.substr(6));
        }
      } else {
        if (line.starts_with("rename to ") || line.starts_with("copy to ")) {
          patch.path = pathName(line.substr(line.find(" to ") + 4), false);
        }

        details += line;
      }

      continue;
    }

    // Lines beginning with --- and +++ inside a hunk are source text.
    previous = line.front();
    if (previous != '-' && previous != '+' && previous != ' ') {
      return false;
    }

    if (previous != '+') {
      if (lines.before == 0) {
        return false;
      }

      --lines.before;
      patch.left += line.substr(1);
      patch.leftLines.push_back(lines.left++);
    }

    if (previous != '-') {
      if (lines.after == 0) {
        return false;
      }

      --lines.after;
      patch.right += line.substr(1);
      patch.rightLines.push_back(lines.right++);
    }
  }

  finishHunk(patch);
  if (patch.hunks.empty()) {
    metadata(patch, details);
  }

  return !lines.active();
}

// With zero lines on one side (e.g. -7,0), Git names the preceding
// line. Convert both forms to counts of lines before the changed range.
std::size_t preceding(std::size_t start, std::size_t count) {
  return count == 0 ? start : start - 1;
}

bool consumeHunk(std::string_view& remaining, const GitPatch& patch, const GitHunkSide& side, std::size_t count) {
  auto excerpt = std::string_view(patch.left).substr(side.start, side.length);
  // The gutter marks a synthetic "No newline" row with zero. Strip the
  // marker and the LF that Git appended to the previous source line.
  if (side.lineCount > count) {
    if (side.lineCount - count != 1 || patch.leftLines.at(side.firstLine + count) != 0) {
      return false;
    }

    const auto marker = excerpt.rfind("\n\\ ");
    if (marker == std::string_view::npos || remaining.size() != marker) {
      return false;
    }

    excerpt = excerpt.substr(0, marker);
  }

  if (!remaining.starts_with(excerpt)) {
    return false;
  }

  remaining.remove_prefix(excerpt.size());
  return true;
}
} // namespace

bool GitGap::reveal(bool fromTop, std::size_t limit) {
  const auto count = std::min(limit, remaining());
  for (std::size_t line = 0; line < count; ++line) {
    if (fromTop) {
      const auto end = text.find('\n', topBytes);
      topBytes = end == std::string_view::npos ? text.size() : end + 1;
      ++topLines;
    } else {
      const auto end = text.size() - bottomBytes;
      const auto start = end < 2 ? std::string_view::npos : text.rfind('\n', end - 2);
      bottomBytes = start == std::string_view::npos ? text.size() : text.size() - start - 1;
      ++bottomLines;
    }
  }

  return count > 0;
}

bool GitPatch::setBase(std::string_view text) {
  gaps.clear();
  if (baseBlob.empty() || hunks.empty() || text.contains('\0')) {
    return false;
  }

  std::vector<GitGap> context;
  context.reserve(hunks.size() + 1);
  std::string_view remaining = text;
  std::size_t leftUsed{};
  std::size_t rightUsed{};
  for (const auto& hunk : hunks) {
    Hunk lines;
    if (!hunk.header.starts_with("@@ -") || !readHeader(hunk.header, lines)) {
      return false;
    }

    const auto leftStart = preceding(lines.left, lines.before);
    const auto rightStart = preceding(lines.right, lines.after);
    if (leftStart < leftUsed || rightStart < rightUsed || leftStart - leftUsed != rightStart - rightUsed) {
      return false;
    }

    const auto count = leftStart - leftUsed;
    std::size_t bytes{};
    for (std::size_t row = 0; row < count; ++row) {
      const auto end = remaining.find('\n', bytes);
      if (end == std::string_view::npos) {
        return false;
      }

      bytes = end + 1;
    }

    context.push_back({.text = std::string(remaining.substr(0, bytes)), .leftLine = leftUsed + 1, .rightLine = rightUsed + 1, .lineCount = count});
    remaining.remove_prefix(bytes);
    if (!consumeHunk(remaining, *this, hunk.left, lines.before)) {
      return false;
    }

    leftUsed = leftStart + lines.before;
    rightUsed = rightStart + lines.after;
  }

  const auto tail = static_cast<std::size_t>(std::ranges::count(remaining, '\n'));
  const auto finalLine = static_cast<std::size_t>(!remaining.empty() && !remaining.ends_with('\n'));
  context.push_back({.text = std::string(remaining), .leftLine = leftUsed + 1, .rightLine = rightUsed + 1, .lineCount = tail + finalLine});
  gaps = std::move(context);
  return true;
}

GitPatchSet GitPatchSet::parse(std::string_view text, std::string_view staged, std::string_view unstaged, std::size_t stagedFiles) {
  GitPatchSet result;
  if (text.starts_with("commit ")) {
    const auto start = text.find("\ndiff ");
    const auto size = start == std::string_view::npos ? text.size() : start + 1;
    result.summary = text.substr(0, size);
    text.remove_prefix(size);
  }

  while (!text.empty()) {
    const auto next = text.find("\ndiff --git ");
    const auto file = text.substr(0, next == std::string_view::npos ? text.size() : next + 1);
    auto& patch = result.files.emplace_back();
    patch.section = result.files.size() <= stagedFiles ? staged : unstaged;
    if (!readFile(file, patch)) {
      // Never interpret a truncated hunk as a deletion.
      metadata(patch, file);
    }

    text.remove_prefix(file.size());
  }

  return result;
}
} // namespace editor::git
