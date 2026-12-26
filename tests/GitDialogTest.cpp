#include "Editor/Project/Git/GitDialog.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>

#define CHECK(condition)                                                                                                                                                                               \
  do {                                                                                                                                                                                                 \
    if (!(condition)) {                                                                                                                                                                                \
      std::fprintf(stderr, "GitDialogTest:%d: %s\n", __LINE__, #condition);                                                                                                                            \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

namespace {
namespace fs = std::filesystem;

struct Fixture {
  fs::path root;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  using std::chrono_literals::operator""ms;
  using std::chrono_literals::operator""s;
  glacier::Application app("Git dialog test");
  glacier::render::Renderer renderer({.vsync = false, .initialWidth = 1200, .initialHeight = 800});
  auto theme = glacier::Theme::glacier();
  theme.metrics.transitionMs = 0;
  constexpr glacier::Rect area{0, 0, 1200, 800};
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-git-dialog-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directory(root, ec));
  Fixture cleanup{root};
  auto project = root / "game";
  CHECK(fs::create_directory(project, ec));
  editor::GitDialog dialog;
  dialog.setCanPull([] {
    return true;
  });

  auto wait = [&] {
    const auto end = std::chrono::steady_clock::now() + 8s;
    while (dialog.busy() && std::chrono::steady_clock::now() < end) {
      dialog.poll();
      if (dialog.busy()) {
        std::this_thread::sleep_for(2ms);
      }
    }

    dialog.layout(area);
    return !dialog.busy();
  };

  auto send = [&](glacier::render::InputEvent event) {
    dialog.handle(renderer, event, area);
    dialog.layout(area);
  };

  auto click = [&](glacier::Vec2 point) {
    send({.type = MouseMove, .x = point.x, .y = point.y});
    send({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true});
    send({.type = MouseUp, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = false});
  };

  auto draw = [&] {
    dialog.layout(area);
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  dialog.setProject(project);
  CHECK(wait() && !dialog.available() && !dialog.open());
  editor::git::Process git(project);
  if (!git.run({"--version"})) {
    return 77;
  }

  CHECK(git.run({"init", "-b", "main"}));
  CHECK(git.run({"config", "user.name", "Editor Test"}) && git.run({"config", "user.email", "ore@example.invalid"}));
  CHECK(git.run({"init", "--bare", "-b", "main", "../bare"}));
  CHECK(git.run({"remote", "add", "origin", "../bare"}));
  CHECK(fs::create_directory(project / "data", ec));
  std::ofstream(project / "data/Map001.json") << "{\n  \"displayName\": \"Fortress\",\n  \"tiles\": [\n1,\n2,\n3,\n4,\n5,\n6,\n7,\n8,\n1\n]\n}\n";
  dialog.setProject(project);
  CHECK(wait() && dialog.available() && dialog.open() && wait());
  draw();
  auto* form = dynamic_cast<glacier::JsonLayout*>(dialog.children().back().get());
  CHECK(form);
  auto hit = [&](const char* id) {
    click(glacier::util::rectCenter(form->widget(id)->geometry()));
  };

  auto* work = dynamic_cast<glacier::TreeView*>(form->widget("workFiles"));
  auto* table = dynamic_cast<glacier::TableView*>(form->widget("paths"));
  auto* preview = dynamic_cast<glacier::DiffView*>(form->widget("preview"));
  CHECK(table && preview && work && work->rowCount() == 2 && preview->changeCount() > 0 && !preview->changeActionsVisible() && work->rowLabel(0) == "data" && work->rowLabel(1) == "Map001.json");
  CHECK(form->widget("stage")->isEnabled() && !form->widget("unstage")->isEnabled());
  hit("stage");
  CHECK(wait() && form->widget("unstage")->isEnabled());
  hit("unstage");
  CHECK(wait() && form->widget("stage")->isEnabled());
  hit("stage");
  CHECK(wait() && !form->widget("commit")->isEnabled());
  hit("message");
  send({.type = TextInput, .text = "Name the fortress"});
  CHECK(form->widget("commit")->isEnabled());
  hit("commit");
  CHECK(wait() && table->rowCount() == 0);
  hit("history");
  CHECK(wait() && table->rowCount() == 1 && table->cellText(0, 2) == "Name the fortress");
  CHECK(form->widget("summary")->isVisible() && preview->changeCount() > 0);
  auto* files = dynamic_cast<glacier::TreeView*>(form->widget("files"));
  CHECK(files && files->isVisible() && files->rowCount() == 2);
  hit("changes");
  CHECK(wait() && !table->rowCount());
  CHECK(git.run({"push", "--set-upstream", "origin", "main"}));
  hit("refresh");
  CHECK(wait() && form->widget("push")->isEnabled() && form->widget("pull")->isEnabled());
  for (auto id : {"push", "pull"}) {
    hit(id);
    CHECK(form->widget("confirm")->isVisible() && !dialog.busy());
    hit("cancel");
    CHECK(!form->widget("confirm")->isVisible() && !dialog.busy());
  }

  std::ofstream(project / "data/Map001.json") << "{\n  \"displayName\": \"Fortress Gates\",\n  \"tiles\": [\n1,\n2,\n3,\n4,\n5,\n6,\n7,\n8,\n2\n]\n}\n";
  std::ofstream(project / "data/Map002.json") << "{}\n";
  hit("refresh");
  CHECK(wait() && work->rowCount() == 3 && !form->widget("pull")->isEnabled());
  draw();
  CHECK(git.run({"add", "data"}) && git.run({"commit", "-m", "Edit both maps"}));
  hit("refresh");
  CHECK(wait());
  hit("history");
  CHECK(wait() && files->rowCount() == 3 && files->selectedRow() == 1);
  files->setExpanded(0, false);
  CHECK(files->rowCount() == 1 && table->selectedRow() == 0);
  files->setExpanded(0, true);
  CHECK(files->rowCount() == 3);
  click(glacier::util::rectCenter(files->rowRect(2)));
  CHECK(files->selectedRow() == 2 && table->selectedRow() == 0 && !dialog.busy());
  CHECK(preview->difference().line(glacier::LineDiff::Side::Right, 0).starts_with("{}"));
  click(glacier::util::rectCenter(files->rowRect(1)));
  CHECK(files->selectedRow() == 1 && preview->difference().line(glacier::LineDiff::Side::Right, 1).contains("Fortress Gates"));
  CHECK(wait());
  draw();
  const auto checkRibbons = [&]<class View>(View& view) {
    if constexpr (requires { view.difference().heading(0); }) {
      const auto& diff = view.difference();
      const auto both = [&] {
        return diff.heading(0).starts_with("@@ -1,5 +1,5 @@") && (diff.heading(6).starts_with("@@ -9,6 +9,6 @@") || diff.heading(7).starts_with("@@ -9,6 +9,6 @@")) && view.changeCount() == 2;
      };

      if (!both() || view.currentChange() != 0) {
        return false;
      }

      hit("nextHunk");
      if (!both() || view.currentChange() != 1 || form->widget("nextHunk")->isEnabled()) {
        return false;
      }

      if constexpr (requires { view.gapRequested; }) {
        if (diff.gap(6) != 1) {
          return false;
        }

        click(glacier::util::rectCenter(view.gapButtonRect(1, true)));
        draw();
        if (diff.gap(6) != -1 || !diff.heading(9).starts_with("@@ -9,6 +9,6 @@") || view.currentChange() != 1 || view.lineNumber(glacier::LineDiff::Side::Right, 7) != 8) {
          return false;
        }
      }

      hit("previousHunk");
      return view.changeCount() == 2 && view.currentChange() == 0 && !form->widget("previousHunk")->isEnabled();
    }

    return true;
  };

  CHECK(checkRibbons(*preview));
  hit("close");
  CHECK(!dialog.isOpen());
  dialog.setProject(project);
  dialog.setProject(project / "data");
  CHECK(wait() && !dialog.available());
  return 0;
}
