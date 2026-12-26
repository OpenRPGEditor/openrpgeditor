#ifndef EDITOR_PROJECT_GIT_GITPATCH_HPP
#define EDITOR_PROJECT_GIT_GITPATCH_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace editor::git {
// Byte offsets into the pane text and zero-based indices into its gutter.
struct GitHunkSide {
  std::size_t start{};
  std::size_t length{};
  std::size_t firstLine{};
  std::size_t lineCount{};
};

struct GitHunk {
  std::string header;
  GitHunkSide left;
  GitHunkSide right;
};

// DiffView aligns shared metadata and context. These are excerpts, not complete files.
struct GitPatch {
  std::string left;
  std::string right;
  std::string path;
  std::string section;
  // Source lines are one-based. Zero suppresses the gutter for metadata.
  std::vector<std::size_t> leftLines;
  std::vector<std::size_t> rightLines;
  std::vector<GitHunk> hunks;
};

struct GitPatchSet {
  std::string summary;
  std::vector<GitPatch> files;

  // Git emits no boundary marker between --cached and working tree diffs.
  [[nodiscard]] static GitPatchSet parse(std::string_view text, std::string_view staged = {}, std::string_view unstaged = {}, std::size_t stagedFiles = 1);
};
} // namespace editor::git

#endif
