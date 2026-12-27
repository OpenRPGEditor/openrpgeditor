#include "Editor/App/EditorExit.hpp"
#include "Editor/App/NoticeDialog.hpp"
#include "Editor/App/ProjectProgress.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"
#include <optional>

#include <cstdio> // IWYU pragma: keep (stderr)
#include <cstdlib>
#include <print>
#include <source_location>
#include <string>
#include <string_view>

namespace {
namespace render = glacier::render;
using enum render::InputEventType;
constexpr glacier::Rect VIEWPORT{.x = 0, .y = 0, .width = 1200, .height = 800};

void require(bool passed, std::source_location where = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "EditorExitTest failed at line {}", where.line());
    std::quick_exit(EXIT_FAILURE);
  }
}

void press(editor::EditorExit& exit, std::string_view label, render::Renderer& renderer) {
  const auto theme = glacier::Theme::glacier();
  renderer.beginFrame(theme);
  exit.render(renderer, theme);
  renderer.endFrame();

  const auto* dialog = exit.activeDialog();
  require(dialog != nullptr);
  for (const auto* id : {"ok", "discard", "cancel"}) {
    const auto* button = dynamic_cast<const glacier::PushButton*>(dialog->findChild(id));
    if (button == nullptr || !button->isVisible() || button->text() != label) {
      continue;
    }

    const auto point = glacier::util::rectCenter(button->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      require(exit.handle({.type = type, .x = point.x, .y = point.y, .button = 1}, VIEWPORT));
    }

    return;
  }

  require(false);
}

void projectProgress(render::Renderer& renderer) {
  const auto theme = glacier::Theme::glacier();
  int paints = 0;
  int reads = 0;
  const auto paint = [&] {
    ++paints;
  };
  editor::ProjectProgress hidden(renderer, theme, false, paint);
  hidden.show(10, "Hidden");
  require(hidden.readProject([&] {
    ++reads;
  }) && reads == 1 &&
          hidden.panel() == nullptr && paints == 0);

  editor::EditorExit exit;
  editor::ProjectProgress progress(renderer, theme, true, paint, &exit);
  const auto* form = dynamic_cast<const glacier::JsonLayout*>(progress.panel());
  require(form != nullptr && !form->isCanvas());
  const auto* bar = dynamic_cast<const glacier::ProgressBar*>(form->widget("progress"));
  const auto* message = dynamic_cast<const glacier::MultiLineLabel*>(form->widget("message"));
  require(bar != nullptr && message != nullptr && message->wordWrap());
  progress.show(30, "Loading data/MapInfos.json  (0/14)");
  require(paints == 1 && bar->value() == 30 && message->text() == "Loading data/MapInfos.json  (0/14)");
  const auto initial = form->geometry();
  require(message->geometry().bottom() <= bar->geometry().y && bar->geometry().bottom() <= initial.bottom());
  require(initial.width <= 468 && bar->geometry().width == initial.width - 28);

  require(exit.handle({.type = Quit}, VIEWPORT) && exit.active());
  const auto* prompt = exit.activeDialog();
  require(prompt != nullptr);
  std::string label = "Loading ";
  for (int part = 0; part < 12; ++part) {
    label += "long translated project folder / ";
  }

  progress.show(64, label);
  require(paints == 2 && message->text() == label && message->lineCount() > 1 && bar->value() == 64);
  require(form->geometry().height > initial.height && form->geometry().bottom() >= bar->geometry().bottom());
  require(prompt->isOpen() && prompt->geometry().contains(glacier::util::rectCenter(form->geometry())));
  require(exit.handle({.type = KeyEscape}, VIEWPORT) && !exit.active() && !exit.confirmed());
  progress.show(100, "Done");
  require(paints == 3 && form->geometry() == initial && bar->value() == 100 && message->text() == "Done");
}

void interruptLoading(render::Renderer& renderer) {
  const auto theme = glacier::Theme::glacier();
  editor::EditorExit exit;
  int paints = 0;
  editor::ProjectProgress progress(
      renderer, theme, true,
      [&] {
        ++paints;
      },
      &exit);
  require(exit.handle({.type = Quit}, VIEWPORT));
  const auto* prompt = exit.activeDialog();
  require(prompt != nullptr);
  progress.show(15, "Loading map");
  require(paints == 1 && prompt->isOpen() && prompt->geometry().width > 0);
  require(exit.handle({.type = KeyEscape}, VIEWPORT));
  require(!exit.active() && !exit.confirmed());
  progress.show(45, "Loading database");
  require(paints == 2);
  require(exit.handle({.type = Quit}, VIEWPORT));
  press(exit, glacier::tr("Quit"), renderer);
  require(exit.confirmed());
  require(!progress.readProject([] {}));
}

void cancelAndRetry(render::Renderer& renderer) {
  editor::NoticeDialog recovery;
  int recovered = 0;
  int discarded = 0;
  recovery.askToRecover(
      "Map001.json",
      [&] {
        ++recovered;
      },
      [&] {
        ++discarded;
      });
  editor::EditorExit exit;
  int requests = 0;
  exit.inspect = [&] {
    ++requests;
    return editor::EditorExit::State{};
  };

  const auto route = [&](const render::InputEvent& event) {
    if (!exit.handle(event, VIEWPORT)) {
      recovery.handle(event, VIEWPORT);
    }
  };

  route({.type = Quit});
  route({.type = Quit});
  require(requests == 1 && exit.active() && recovery.isOpen());
  press(exit, glacier::tr("Cancel"), renderer);
  require(!exit.active() && !exit.confirmed() && recovery.isOpen());
  route({.type = Quit});
  route({.type = KeyEscape});
  require(requests == 2 && !exit.active() && !exit.confirmed());
  require(recovery.isOpen() && recovered == 0 && discarded == 0);
  route({.type = KeyEnter});
  require(!recovery.isOpen() && recovered == 1 && discarded == 0);
}

void dirtyExit(render::Renderer& renderer) {
  editor::EditorExit exit;
  exit.inspect = [] {
    return editor::EditorExit::State{.project = "Example", .modified = true, .dialog = true};
  };
  int attempts = 0;
  exit.save = [&] {
    require(exit.saving());
    ++attempts;
    return attempts == 1 ? std::string("External edit") : std::string{};
  };

  require(exit.handle({.type = Quit}, VIEWPORT, false));
  press(exit, glacier::tr("Save"), renderer);
  require(exit.active() && !exit.confirmed() && !exit.saving() && attempts == 1);
  require(exit.handle({.type = KeyEnter}, VIEWPORT, false));
  require(!exit.active() && !exit.confirmed());
  require(exit.handle({.type = Quit}, VIEWPORT, false));
  require(exit.handle({.type = KeyEnter}, VIEWPORT, false));
  require(exit.confirmed() && attempts == 2);

  editor::EditorExit discard;
  discard.inspect = exit.inspect;
  discard.save = exit.save;
  require(discard.handle({.type = Quit}, VIEWPORT, false));
  press(discard, glacier::tr("Discard"), renderer);
  require(discard.confirmed() && attempts == 2);
}

void pendingExit() {
  editor::EditorExit exit;
  exit.inspect = [] {
    return editor::EditorExit::State{.project = "Example", .modified = true};
  };
  bool ready = false;
  exit.save = [&] -> std::optional<std::string> {
    if (!ready) {
      return std::nullopt;
    }

    return std::string{};
  };

  require(exit.handle({.type = Quit}, VIEWPORT, false));
  require(exit.handle({.type = KeyEnter}, VIEWPORT));
  exit.poll();
  require(exit.waiting() && !exit.confirmed());
  exit.cancelWait();
  exit.poll();
  require(!exit.active() && !exit.confirmed());
  require(exit.handle({.type = Quit}, VIEWPORT, false));
  require(exit.handle({.type = KeyEnter}, VIEWPORT));
  ready = true;
  exit.poll();
  require(!exit.waiting() && exit.confirmed());
}

void busyExit() {
  editor::EditorExit exit;
  bool writing = true;
  int saves = 0;
  exit.inspect = [] {
    return editor::EditorExit::State{.project = "Example", .modified = true, .dialog = true};
  };
  exit.writing = [&] {
    return writing;
  };
  exit.save = [&] {
    ++saves;
    return std::string{};
  };

  require(exit.handle({.type = Quit}, VIEWPORT, false));
  require(exit.handle({.type = KeyEnter}, VIEWPORT));
  exit.poll();
  require(exit.waiting() && !exit.confirmed() && saves == 0);
  require(exit.handle({.type = Quit}, VIEWPORT));
  writing = false;
  exit.poll();
  exit.poll();
  require(exit.confirmed() && !exit.waiting() && saves == 1);
}
} // namespace

int main() {
  const glacier::Application application("Editor exit tests");
  render::Renderer renderer({.vsync = false, .initialWidth = 1200, .initialHeight = 800});
  projectProgress(renderer);
  interruptLoading(renderer);
  cancelAndRetry(renderer);
  dirtyExit(renderer);
  pendingExit();
  busyExit();

  editor::EditorExit clean;
  require(!clean.handle({.type = KeyEnter}, VIEWPORT, false));
  require(clean.handle({.type = Quit}, VIEWPORT, false));
  require(clean.confirmed() && !clean.active());

  editor::EditorExit dialog;
  dialog.inspect = [] {
    return editor::EditorExit::State{.project = "Example", .modified = false, .dialog = true};
  };
  require(dialog.handle({.type = Quit}, VIEWPORT, false) && dialog.active());
  press(dialog, glacier::tr("Quit"), renderer);
  require(dialog.confirmed() && !dialog.active());
}
