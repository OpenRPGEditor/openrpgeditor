#ifndef EDITOR_PROJECT_GIT_GITPATCH_HPP
#define EDITOR_PROJECT_GIT_GITPATCH_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace editor::git {
// DiffView aligns shared metadata and context. These are excerpts, not complete files.
struct GitPatch {
  std::string left;
  std::string right;
  std::string summary;
  // Source lines are one-based. Zero suppresses the gutter for metadata.
  std::vector<std::size_t> leftLines;
  std::vector<std::size_t> rightLines;

  [[nodiscard]] static GitPatch parse(std::string_view text, std::string_view staged = {}, std::string_view unstaged = {});
};
} // namespace editor::git

#endif
