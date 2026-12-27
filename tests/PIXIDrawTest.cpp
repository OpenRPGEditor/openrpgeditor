#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using editor::PIXIShim;
using editor::ScriptPreview;
using glacier::Color;
using glacier::Rect;
using glacier::Vec2;
namespace render = glacier::render;
constexpr Rect BOUNDS{.x = 20, .y = 20, .width = 200, .height = 200};
constexpr Rect FRAME{.x = 20, .y = 70, .width = 200, .height = 100};
constexpr Rect CLIP{.x = 60, .y = 65, .width = 150, .height = 100};

ScriptPreview::Result record(std::string_view source) {
  return ScriptPreview::run(source, ScriptPreview::Version::MV, 100, 50);
}

bool hasInk(const render::DrawList& list, std::uint32_t rgb) {
  return std::ranges::any_of(list.vertices, [rgb](const auto& vertex) {
    return vertex.colorABGR == Color::fromHex(rgb).toABGR32();
  });
}

bool transform(render::Renderer& renderer) {
  const auto invalid = std::numeric_limits<float>::infinity();
  if (PIXIShim::previewFrame(BOUNDS, 100, 50) != FRAME || PIXIShim::previewFrame(BOUNDS, 50, 100) != Rect{.x = 70, .y = 20, .width = 100, .height = 200} ||
      PIXIShim::previewFrame(BOUNDS, 0, 4) != Rect{} || PIXIShim::previewFrame(BOUNDS, 4, ScriptPreview::MAX_DIMENSION + 1) != Rect{} ||
      PIXIShim::previewFrame({.x = invalid, .y = 0, .width = 10, .height = 10}, 10, 10) != Rect{}) {
    return false;
  }

  const auto result = record(R"(
    graphics.beginFill(0x113355, 0.5).drawRect(25, 5, 20, 10);
    graphics.drawRect(105, 0, 5, 5).endFill().drawRect(40, 0, 5, 5);
  )");
  renderer.pushClipRect(CLIP);
  PIXIShim::drawPreview(renderer, BOUNDS, result, 100, 50);
  const auto& list = renderer.drawList();
  const bool matches = result.error.empty() && renderer.currentClipRect() == CLIP && list.commands.size() == 1 &&
                       list.commands.front().clipRect == Rect{.x = 60, .y = 70, .width = 150, .height = 95} && list.vertices.size() == 4 && list.vertices.front().position == Vec2{.x = 70, .y = 80} &&
                       list.vertices.back().position == Vec2{.x = 70, .y = 100} && list.vertices.front().colorABGR == Color::fromHex(0x113355, .5F).toABGR32();
  renderer.popClipRect();
  return matches;
}

bool shapes(render::Renderer& renderer) {
  const auto result = record(R"(
    graphics.beginFill(0x5511aa).drawRect(5, 5, 10, 5);
    graphics.clear().drawRect(5, 5, 10, 5);
    graphics.beginFill(0x445566).drawRoundedRect(5, 5, 15, 10, 20);
    graphics.beginFill(0x227733).drawCircle(60, 10, 8).endFill();
    graphics.beginFill(0x776655).drawEllipse(50, 25, 20, 5).endFill();
    graphics.lineStyle(2, 0x1188ee).drawEllipse(20, 20, 3, 5);
    graphics.lineStyle(2, 0x994411).drawRect(40, 5, 6, 8);
    graphics.lineStyle(2, 0xbb66ff).moveTo(5, 40).lineTo(10, 42).lineTo(25, 38).closePath();
    graphics.lineStyle().beginFill(0x556677).moveTo(60, 35).lineTo(70, 35).lineTo(70, 45).lineTo(65, 40).lineTo(60, 45).closePath();
  )");
  PIXIShim::drawPreview(renderer, BOUNDS, result, 100, 50);
  const auto& list = renderer.drawList();
  if (!result.error.empty() || hasInk(list, 0x5511aa) || !hasInk(list, 0x445566) || !hasInk(list, 0x227733) || !hasInk(list, 0x1188ee) || !hasInk(list, 0x994411) || !hasInk(list, 0xbb66ff) ||
      !hasInk(list, 0x556677)) {
    return false;
  }

  // PIXI uses radii. Verify actual bounds of the wide ellipse, independently of its tessellation.
  bool left = false;
  bool top = false;
  bool right = false;
  bool bottom = false;
  for (const auto& vertex : list.vertices) {
    const auto point = vertex.position;
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
      return false;
    }

    if (vertex.colorABGR == Color::fromHex(0x776655).toABGR32()) {
      if (!Rect{.x = 80, .y = 110, .width = 80, .height = 20}.contains(point)) {
        return false;
      }

      left |= point.x == 80;
      right |= point.x == 160;
      top |= point.y == 110;
      bottom |= point.y == 130;
    }
  }

  return left && top && right && bottom;
}

bool labels(render::Renderer& renderer) {
  const auto result = ScriptPreview::run(R"(
    const title = new PIXI.Text("Q\r\nQ", {fill:"#3388CC"});
    title.position.set(20, 8);
    SceneManager._scene.addChild(title);
    graphics.clear();
    title.x = 400;
    SceneManager._scene.addChild(title);
  )",
                                         ScriptPreview::Version::MZ, 200, 100);
  PIXIShim::drawPreview(renderer, BOUNDS, result, 200, 100);
  const auto& list = renderer.drawList();
  return result.error.empty() && hasInk(list, 0x3388cc) && list.vertices.size() == 8 && list.vertices.front().position.x >= 40 &&
         list.vertices.back().position.y > list.vertices.front().position.y + 20 && list.commands.front().clipRect == FRAME;
}

bool failed(render::Renderer& renderer) {
  auto result = record("graphics.beginFill(0xffffff).drawRect(20, 10, 40, 15)");
  const auto original = renderer.currentClipRect();
  PIXIShim::drawPreview(renderer, {}, result, 100, 50);
  PIXIShim::drawPreview(renderer, {.x = 400, .y = 300, .width = 20, .height = 10}, result, 100, 50);
  result.error = "Execution failed";
  PIXIShim::drawPreview(renderer, BOUNDS, result, 100, 50);
  result.error.clear();
  result.commands.resize(ScriptPreview::MAX_COMMANDS + 1);
  PIXIShim::drawPreview(renderer, BOUNDS, result, 100, 50);
  return renderer.drawList().vertices.empty() && renderer.currentClipRect() == original;
}
} // namespace

int main() {
  render::Renderer renderer({.backend = render::BackendType::Null, .initialWidth = 320, .initialHeight = 240});
  if (!renderer.isValid()) {
    std::cerr << renderer.lastError() << "\n";
    return 1;
  }

  auto theme = glacier::Theme::dark();
  theme.metrics.autoTextContrast = false;
  int index = 1;
  for (const auto check : {transform, shapes, labels, failed}) {
    renderer.beginFrame(theme);
    const bool passed = check(renderer);
    renderer.endFrame(false);
    ++index;
    if (!passed) {
      std::cerr << "PIXI drawing check " << index << " failed\n";
      return index;
    }
  }

  return 0;
}
