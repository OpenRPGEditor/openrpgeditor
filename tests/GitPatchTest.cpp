#include "Editor/Project/Git/GitPatch.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <print>
#include <source_location>
#include <string>
#include <vector>

namespace {
using Lines = std::vector<std::size_t>;
} // namespace

int main() {
  using editor::git::GitPatchSet;
  bool passed = true;
  const auto check = [&](bool ok, std::source_location source = std::source_location::current()) {
    if (!ok) {
      std::println(stderr, "GitPatchTest failed on line {}", source.line());
      passed = false;
    }
  };

  // git diff --no-index -U1 over seq 20, inserting a line after 3 and replacing 17.
  const auto excerpt = GitPatchSet::parse(R"(diff --git a/before.txt b/after.txt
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
  check(excerpt.files.size() == 1);
  const auto& diff = excerpt.files.at(0);
  check(diff.path == "after.txt");
  check(diff.leftLines == Lines{3, 4, 16, 17, 18});
  check(diff.rightLines == Lines{3, 4, 5, 17, 18, 19});
  check(diff.left == "3\n4\n16\n17\n18\n");
  check(diff.right == "3\nextra\n4\n16\nseventeen\n18\n");

  check(diff.hunks.size() == 2);
  const auto& first = diff.hunks.at(0);
  const auto& second = diff.hunks.at(1);
  check(first.header == "@@ -3,2 +3,3 @@" && second.header == "@@ -16,3 +17,3 @@");
  check(diff.left.substr(first.left.start, first.left.length) == "3\n4\n");
  check(diff.right.substr(first.right.start, first.right.length) == "3\nextra\n4\n");
  check(diff.left.substr(second.left.start, second.left.length) == "16\n17\n18\n");
  check(diff.right.substr(second.right.start, second.right.length) == "16\nseventeen\n18\n");
  check(first.left.firstLine == 0 && first.left.lineCount == 2);
  check(first.right.firstLine == 0 && first.right.lineCount == 3);
  check(second.left.firstLine == 2 && second.left.lineCount == 3 && diff.leftLines.at(second.left.firstLine) == 16);
  check(second.right.firstLine == 3 && second.right.lineCount == 3 && diff.rightLines.at(second.right.firstLine) == 17);

  const auto changes = GitPatchSet::parse("diff --git a/map b/map\nindex 123..456 100644\n--- a/map\n+++ b/map\n@@ -1,2 +1,2 @@ Map\n context\n--- old\n+++ new\n@@ -7 +7 @@\n-2024\n+2025\n");
  check(changes.files.at(0).left == "context\n-- old\n2024\n");
  check(changes.files.at(0).right == "context\n++ new\n2025\n");

  check(changes.files.at(0).hunks.at(0).header == "@@ -1,2 +1,2 @@ Map");

  const auto both = GitPatchSet::parse("diff --git a/a b/a\n@@ -1 +1 @@\n-a\n+b\ndiff --git a/a b/a\n@@ -1 +1 @@\n-b\n+c\n", "Staged", "Unstaged");
  check(both.files.size() == 2);
  check(both.files.at(0).section == "Staged" && both.files.at(0).left == "a\n" && both.files.at(0).right == "b\n");
  check(both.files.at(1).section == "Unstaged" && both.files.at(1).left == "b\n" && both.files.at(1).right == "c\n");

  const auto history = GitPatchSet::parse("commit abc\n    +comment\ndiff --git a/x b/x\n--- /dev/null\n+++ b/x\n@@ -0,0 +1 @@\n+new\ndiff --git a/y b/y\n@@ -1 +0,0 @@\n-old\n");
  check(history.summary == "commit abc\n    +comment\n");
  check(history.files.size() == 2);
  check(history.files.at(0).path == "x" && history.files.at(0).left.empty() && history.files.at(0).right == "new\n");
  check(history.files.at(1).path == "y" && history.files.at(1).left == "old\n" && history.files.at(1).right.empty());

  check(history.files.at(0).hunks.at(0).left.length == 0 && history.files.at(0).hunks.at(0).left.lineCount == 0);
  check(history.files.at(1).hunks.at(0).right.length == 0 && history.files.at(1).hunks.at(0).right.lineCount == 0);

  const auto deleted = GitPatchSet::parse("diff --git a/old name b/old name\ndeleted file mode 100644\nindex 123..000\n--- a/old name\t\n+++ /dev/null\n@@ -1 +0,0 @@\n-text\n");
  check(deleted.files.at(0).path == "old name" && deleted.files.at(0).left == "text\n" && deleted.files.at(0).right.empty());

  const auto special = GitPatchSet::parse(R"(diff --git "a/\346\227\245.txt" "b/\346\227\245.txt"
old mode 100644
new mode 100755
diff --git a/name b/foo b/name b/foo
index 123..456 100644
Binary files a/name b/foo and b/name b/foo differ
diff --git "a/x\"y" "b/x\"y"
--- "a/x\"y"
+++ "b/x\"y"
@@ -1 +1 @@
-a
+b
diff --git a/old b/new
similarity index 100%
rename from old
rename to new
)",
                                          "Index", "Local", 2);
  check(special.files.size() == 4);
  check(special.files.at(0).path == "日.txt" && special.files.at(0).left == "old mode 100644\nnew mode 100755\n");
  check(special.files.at(1).path == "name b/foo" && special.files.at(1).right.starts_with("Binary files "));
  check(special.files.at(2).path == "x\"y" && special.files.at(2).left == "a\n");
  check(special.files.at(3).path == "new");
  check(special.files.at(0).section == "Index" && special.files.at(1).section == "Index");
  check(special.files.at(2).section == "Local" && special.files.at(3).section == "Local");

  const auto end = GitPatchSet::parse("@@ -1 +1 @@\n-old\n\\ No newline at end of file\n+new\n");
  check(end.files.at(0).left == "old\n\\ No newline at end of file\n");
  check(end.files.at(0).right == "new\n");
  check(end.files.at(0).leftLines == Lines{1, 0});
  check(end.files.at(0).rightLines == Lines{1});

  check(end.files.at(0).hunks.at(0).left.lineCount == 2);
  check(end.files.at(0).hunks.at(0).left.length == end.files.at(0).left.size());

  const std::string base(40, 'a');
  const std::string next(40, 'b');
  const std::string index = "diff --git a/file b/file\nindex " + base + ".." + next + " 100644\n";
  auto context = GitPatchSet::parse(index + "@@ -1,0 +2 @@\n+added\n@@ -4 +4,0 @@\n-removed\n").files.front();
  check(context.baseBlob == base && context.gaps.empty());
  check(context.setBase("intro\nb\nc\nremoved\ntail\nend"));
  check(context.gaps.size() == 3);
  if (context.gaps.size() == 3) {
    const auto& prefix = context.gaps.front();
    const auto& middle = context.gaps.at(1);
    const auto& suffix = context.gaps.back();
    check(prefix.text == "intro\n" && prefix.leftLine == 1 && prefix.rightLine == 1 && prefix.lineCount == 1);
    check(middle.text == "b\nc\n" && middle.leftLine == 2 && middle.rightLine == 3 && middle.lineCount == 2);
    check(suffix.text == "tail\nend" && suffix.leftLine == 5 && suffix.rightLine == 5 && suffix.lineCount == 2);
  }

  auto& edge = context.gaps.back();
  check(edge.reveal(false, 1) && edge.remaining() == 1 && edge.bottomBytes == 3);
  check(edge.reveal(true, 20) && edge.remaining() == 0 && edge.topBytes == 5);
  check(!edge.reveal(false, 20));

  check(!context.setBase("intro\nb\nc\nother\ntail\nend") && context.gaps.empty());
  check(!context.setBase("short\n") && context.gaps.empty());
  check(!context.setBase(std::string("intro\nb\nc\nremoved\n") + '\0'));
  auto finalLine = GitPatchSet::parse(index + "@@ -1 +1 @@\n-old\n\\ No newline at end of file\n+new\n").files.front();
  check(finalLine.setBase("old") && finalLine.gaps.size() == 2 && finalLine.gaps.front().lineCount == 0 && finalLine.gaps.back().lineCount == 0);
  check(!finalLine.setBase("old\n") && finalLine.gaps.empty());
  auto broken = GitPatchSet::parse(index + "@@ -2 +1 @@\n-a\n+b\n").files.front();
  check(!broken.setBase("x\na\n"));
  check(diff.baseBlob.empty());
  for (const auto& invalid : {std::string(40, '0'), std::string(40, 'g'), std::string(40, '-'), std::string(39, 'a')}) {
    std::string header = "index ";
    header += invalid;
    header += "..";
    header += next;
    check(GitPatchSet::parse(header + "\n@@ -1 +1 @@\n-a\n+b\n").files.front().baseBlob.empty());
  }

  const std::string longId(64, 'c');
  auto full = GitPatchSet::parse("index " + longId + ".." + std::string(64, 'd') + "\n@@ -1,2 +1,2 @@\n a\r\n-old\r\n+new\r\n").files.front();
  check(full.baseBlob == longId && full.setBase("a\r\nold\r\nrest\r\n") && full.gaps.back().text == "rest\r\n");
  check(!full.setBase("x\r\nold\r\nrest\r\n"));

  check(GitPatchSet::parse("").files.empty());
  check(GitPatchSet::parse("commit abc\n").files.empty());
  for (const auto* text : {"Binary files a/a.png and b/a.png differ\n", "@@ -1 +1 @@\n-old\n", "@@ -x +y @@\n-old\n+new\n", "fatal: missing repository"}) {
    const auto fallback = GitPatchSet::parse(text);
    const auto& raw = fallback.files.at(0);
    check(raw.hunks.empty());
    check(raw.left == text && raw.right == text);
    check(raw.leftLines == raw.rightLines);
    check(std::ranges::all_of(raw.leftLines, [](std::size_t line) {
      return line == 0;
    }));
  }

  return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
