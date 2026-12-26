#include "Editor/Project/Git/GitPatch.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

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
} // namespace

GitPatch GitPatch::parse(std::string_view text, std::string_view staged, std::string_view unstaged) {
  GitPatch result;
  Hunk lines;
  char previous{};
  size_t sections{};
  auto rest = text;
  if (rest.starts_with("commit ")) {
    const auto start = rest.find("\ndiff ");
    const auto size = start == std::string_view::npos ? rest.size() : start + 1;
    result.summary = rest.substr(0, size);
    rest.remove_prefix(size);
  }

  std::string_view source;
  std::string_view file;
  const auto shared = [&](std::string_view line) {
    result.left += line;
    result.right += line;
    result.leftLines.push_back(0);
    result.rightLines.push_back(0);
  };

  const auto heading = [&] {
    if (file.empty()) {
      return;
    }

    if (file.starts_with("a/") || file.starts_with("b/")) {
      file.remove_prefix(2);
    }

    shared(file);
    result.left += '\n';
    result.right += '\n';
    file = {};
  };

  // A malformed or truncated patch must never suggest that a line was removed.
  const auto raw = [&] {
    GitPatch fallback;
    fallback.left = text;
    fallback.right = text;
    const auto count = static_cast<size_t>(std::ranges::count(text, '\n'));
    fallback.leftLines.resize(text.ends_with('\n') ? count : count + 1);
    fallback.rightLines = fallback.leftLines;
    return fallback;
  };

  while (!rest.empty()) {
    const auto newline = rest.find('\n');
    const auto line = rest.substr(0, newline == std::string_view::npos ? rest.size() : newline + 1);
    rest.remove_prefix(line.size());
    if (line.starts_with("\\ ") && previous != '\0') {
      // Git emits this marker after the affected line, outside the hunk counts.
      if (previous != '+') {
        result.left += line;
        result.leftLines.push_back(0);
      }

      if (previous != '-') {
        result.right += line;
        result.rightLines.push_back(0);
      }

      previous = {};
      continue;
    }

    if (!lines.active()) {
      previous = {};
      if (line.starts_with("diff --git ")) {
        heading();
        ++sections;
        source = {};
        constexpr std::string_view prefix = "diff --git ";
        file = line.substr(prefix.size());
        file = file.substr(0, file.find('\n'));
        if (const auto split = file.rfind(" b/"); split != std::string_view::npos) {
          file.remove_prefix(split + 1);
        }

        std::string_view label;
        if (sections == 1) {
          label = staged;
        } else if (sections == 2) {
          label = unstaged;
        }

        if (!label.empty()) {
          shared(label);
          result.left += '\n';
          result.right += '\n';
        }

        continue;
      }

      if (sections > 0 && line.starts_with("index ")) {
        continue;
      }

      if (line.starts_with("--- ") || line.starts_with("+++ ")) {
        auto path = line.substr(4);
        path = path.substr(0, path.find_first_of("\t\n"));
        if (line.starts_with("--- ")) {
          source = path;
        } else {
          file = path == "/dev/null" ? source : path;
          heading();
        }

        continue;
      }

      if (line.starts_with("Binary files ")) {
        file = {};
      }

      if (line.starts_with("@@ -")) {
        heading();
      }

      if (line.starts_with("@@ -") && !readHeader(line, lines)) {
        return raw();
      }

      shared(line);
      continue;
    }

    // Lines beginning with --- and +++ inside a hunk are source text.
    previous = line.front();
    if (previous != '-' && previous != '+' && previous != ' ') {
      return raw();
    }

    if (previous != '+') {
      if (lines.before == 0) {
        return raw();
      }

      --lines.before;
      result.left += line.substr(1);
      result.leftLines.push_back(lines.left++);
    }

    if (previous != '-') {
      if (lines.after == 0) {
        return raw();
      }

      --lines.after;
      result.right += line.substr(1);
      result.rightLines.push_back(lines.right++);
    }
  }

  if (lines.active()) {
    return raw();
  }

  heading();
  return result;
}
} // namespace editor::git
