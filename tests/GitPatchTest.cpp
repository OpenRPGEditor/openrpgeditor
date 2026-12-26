#include "Editor/Project/Git/GitPatch.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <print>
#include <source_location>
#include <vector>

namespace {
using Lines = std::vector<std::size_t>;
} // namespace

int main() {
  using editor::git::GitPatch;
  bool passed = true;
  const auto check = [&](bool ok, std::source_location source = std::source_location::current()) {
    if (!ok) {
      std::println(stderr, "GitPatchTest failed on line {}", source.line());
      passed = false;
    }
  };

  // git diff --no-index -U1 over seq 20, inserting a line after 3 and replacing 17.
  const auto excerpt = GitPatch::parse(R"(diff --git a/before.txt b/after.txt
index 0ff3bbb..c663ccf 100644
--- a/before.txt
+++ b/after.txt
@@ -3,2 +3,3 @@
 3
+extra
 4
@@ -16,3 +17,3 @@
 16
-17
+seventeen
 18
)");
  check(excerpt.leftLines == Lines{0, 0, 3, 4, 0, 16, 17, 18});
  check(excerpt.rightLines == Lines{0, 0, 3, 4, 5, 0, 17, 18, 19});

  const auto changes = GitPatch::parse("diff --git a/map b/map\nindex 123..456 100644\n--- a/map\n+++ b/map\n@@ -1,2 +1,2 @@ Map\n context\n--- old\n+++ new\n@@ -7 +7 @@\n-2024\n+2025\n");
  check(changes.left == "map\n@@ -1,2 +1,2 @@ Map\ncontext\n-- old\n@@ -7 +7 @@\n2024\n");
  check(changes.right == "map\n@@ -1,2 +1,2 @@ Map\ncontext\n++ new\n@@ -7 +7 @@\n2025\n");

  const auto both = GitPatch::parse("diff --git a/a b/a\n@@ -1 +1 @@\n-a\n+b\ndiff --git a/a b/a\n@@ -1 +1 @@\n-b\n+c\n", "Staged", "Unstaged");
  check(both.left == "Staged\na\n@@ -1 +1 @@\na\nUnstaged\na\n@@ -1 +1 @@\nb\n");
  check(both.right == "Staged\na\n@@ -1 +1 @@\nb\nUnstaged\na\n@@ -1 +1 @@\nc\n");

  check(both.leftLines == Lines{0, 0, 0, 1, 0, 0, 0, 1});
  check(both.leftLines == both.rightLines);

  const auto history = GitPatch::parse("commit abc\n    +comment\ndiff --git a/x b/x\n--- /dev/null\n+++ b/x\n@@ -0,0 +1 @@\n+new\ndiff --git a/y b/y\n@@ -1 +0,0 @@\n-old\n");
  check(history.summary == "commit abc\n    +comment\n");
  check(history.left == "x\n@@ -0,0 +1 @@\ny\n@@ -1 +0,0 @@\nold\n");
  check(history.right == "x\n@@ -0,0 +1 @@\nnew\ny\n@@ -1 +0,0 @@\n");

  check(history.leftLines == Lines{0, 0, 0, 0, 1});
  check(history.rightLines == Lines{0, 0, 1, 0, 0});

  const auto deleted = GitPatch::parse("diff --git a/old name b/old name\ndeleted file mode 100644\nindex 123..000\n--- a/old name\t\n+++ /dev/null\n@@ -1 +0,0 @@\n-text\n");
  check(deleted.left == "deleted file mode 100644\nold name\n@@ -1 +0,0 @@\ntext\n");
  check(deleted.right == "deleted file mode 100644\nold name\n@@ -1 +0,0 @@\n");

  const auto end = GitPatch::parse("@@ -1 +1 @@\n-old\n\\ No newline at end of file\n+new\n");
  check(end.left == "@@ -1 +1 @@\nold\n\\ No newline at end of file\n");
  check(end.right == "@@ -1 +1 @@\nnew\n");

  check(end.leftLines == Lines{0, 1, 0});
  check(end.rightLines == Lines{0, 1});

  for (const auto* text : {"", "Binary files a/a.png and b/a.png differ\n", "@@ -1 +1 @@\n-old\n", "@@ -x +y @@\n-old\n+new\n", "fatal: missing repository"}) {
    const auto raw = GitPatch::parse(text);
    check(raw.left == text && raw.right == text);
    check(raw.leftLines == raw.rightLines);
    check(std::ranges::all_of(raw.leftLines, [](std::size_t line) {
      return line == 0;
    }));
  }

  return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
