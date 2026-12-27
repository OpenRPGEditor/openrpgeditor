#include "Editor/Scripting/Preview/ScriptPreviewDialog.hpp"
#include "Editor/Scripting/Preview/ScriptPreview.hpp"

#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/views/TreeView.hpp"

#include <algorithm>
#include <iostream>
#include <source_location>
#include <string>
#include <utility>

namespace {
namespace render = glacier::render;
using editor::ScriptPreview;
using editor::ScriptPreviewDialog;
using glacier::LayoutDirection;
using glacier::Rect;
using Version = ScriptPreview::Version;
using enum render::InputEventType;

constexpr Rect VIEWPORT{.width = 1160, .height = 830};

bool failed(const std::source_location& where = std::source_location::current()) {
  std::cerr << "ScriptPreviewDialogTest failed at line " << where.line() << "\n";
  return false;
}

void click(ScriptPreviewDialog& dialog, const glacier::Widget& widget) {
  const auto bounds = widget.geometry();
  const float mouseX = bounds.x + (bounds.width * .5F);
  const float mouseY = bounds.y + (bounds.height * .5F);
  dialog.handle({.type = MouseMove, .x = mouseX, .y = mouseY}, VIEWPORT);
  dialog.handle({.type = MouseDown, .x = mouseX, .y = mouseY, .button = 1}, VIEWPORT);
  dialog.handle({.type = MouseUp, .x = mouseX, .y = mouseY, .button = 1}, VIEWPORT);
}

bool exercise(render::Renderer& renderer, LayoutDirection direction) {
  ScriptPreviewDialog preview;
  preview.setLayoutDirection(direction);
  if (!preview.ready() || preview.isOpen() || preview.show({}, Version::MV, 0, 624)) {
    return failed();
  }

  const auto* stage = dynamic_cast<glacier::Widget*>(preview.findChild("drawing"));
  auto* tree = dynamic_cast<glacier::TreeView*>(preview.findChild("gameState"));
  const auto* inspect = dynamic_cast<glacier::CheckBox*>(preview.findChild("inspect"));
  const auto* location = dynamic_cast<glacier::PushButton*>(preview.findChild("sourceLocation"));
  const auto* console = dynamic_cast<glacier::MultiLineLabel*>(preview.findChild("console"));
  const auto* close = dynamic_cast<glacier::PushButton*>(preview.findChild("closePreview"));
  if (stage == nullptr || tree == nullptr || inspect == nullptr || location == nullptr || console == nullptr || close == nullptr) {
    return failed();
  }

  const auto theme = glacier::Theme::dark();
  const auto draw = [&] {
    renderer.beginFrame(theme);
    preview.render(renderer, theme);
    const auto ink = glacier::Color::fromHex(0x07c1bc).toABGR32();
    const bool painted = std::ranges::any_of(renderer.drawList().vertices, [ink](const auto& vertex) {
      return vertex.colorABGR == ink;
    });
    renderer.endFrame(false);
    return painted;
  };

  ScriptPreview::Result sample;
  using Kind = ScriptPreview::Command::Kind;
  sample.commands = {{.kind = Kind::BeginFill, .color = 0x07c1bc}, {.kind = Kind::DrawRect, .x = 8, .y = 15, .width = 32, .height = 16}};
  sample.messages = {"First", "Second"};
  sample.inspections = {{.group = "Switches", .name = "A", .value = "true"}, {.group = "Actors", .name = "Hero", .value = "7"}, {.group = "Switches", .name = "B", .value = "false"}};
  if (!preview.show(std::move(sample), Version::MZ, 816, 624) || preview.show({}, Version::MV, 816, 624) || !draw() || !draw() || console->text() != "First\nSecond" ||
      !preview.title().contains("MZ") || tree->isVisible() || !inspect->isVisible() || inspect->isChecked() || location->isVisible()) {
    return failed();
  }

  click(preview, *inspect);
  if (!draw() || !tree->isVisible() || tree->rowCount() != 5 || tree->rowLabel(0) != "Switches" || tree->cellText(1, 1) != "true" || tree->cellText(2, 0) != "B" || tree->rowLabel(3) != "Actors" ||
      tree->cellText(4, 1) != "7" || tree->geometry().width < 100 || stage->geometry().height < 100) {
    return failed();
  }

  const bool rtl = direction == LayoutDirection::RightToLeft;
  if (rtl ? tree->geometry().right() > stage->geometry().x : stage->geometry().right() > tree->geometry().x) {
    return failed();
  }

  constexpr Rect narrow{.width = 640, .height = 420};
  preview.handle({.type = MouseMove}, narrow);
  if (stage->geometry().width < 200 || stage->geometry().height < 100 || console->geometry().height < 20 || close->geometry().bottom() > narrow.bottom() ||
      (rtl ? tree->geometry().right() > stage->geometry().x : stage->geometry().right() > tree->geometry().x)) {
    return failed();
  }

  preview.handle({.type = KeyEscape}, VIEWPORT);
  if (preview.isOpen() || !tree->roots().empty() || !console->text().empty()) {
    return failed();
  }

  ScriptPreview::Result failure;
  failure.line = 3;
  failure.column = 7;
  failure.error = "Line 3\n    at example.js:3:7";
  for (int index = 0; index < 36; ++index) {
    failure.messages.push_back(std::to_string(index));
  }

  int line = 0;
  int column = 0;
  preview.locationRequested.connect([&](int row, int offset) {
    line = row;
    column = offset;
  });

  if (!preview.show(std::move(failure), Version::MV, 816, 624) || draw() || tree->isVisible() || inspect->isVisible() || !location->isVisible() || !console->text().contains("example.js:3:7")) {
    return failed();
  }

  const auto log = console->geometry();
  preview.handle({.type = MouseMove, .x = log.x + 3, .y = log.y + 3}, VIEWPORT);
  preview.handle({.type = MouseWheel, .y = -2}, VIEWPORT);
  if (console->firstVisibleLine() == 0) {
    return failed();
  }

  click(preview, *location);
  if (preview.isOpen() || line != 3 || column != 7 || preview.result() != glacier::DialogCode::Accepted) {
    return failed();
  }

  if (!preview.show({}, Version::MV, 640, 480) || draw() || console->firstVisibleLine() != 0 || location->isVisible() || inspect->isVisible()) {
    return failed();
  }

  click(preview, *close);
  return !preview.isOpen() && preview.result() == glacier::DialogCode::Rejected;
}
} // namespace

int main() {
  render::Renderer renderer({.backend = render::BackendType::Null, .initialWidth = 1160, .initialHeight = 830});
  if (!renderer.isValid()) {
    std::cerr << renderer.lastError() << "\n";
    return 1;
  }

  if (!exercise(renderer, LayoutDirection::LeftToRight)) {
    return 2;
  }

  if (!exercise(renderer, LayoutDirection::RightToLeft)) {
    return 3;
  }

  return 0;
}
