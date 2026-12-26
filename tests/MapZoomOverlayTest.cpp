#include "Editor/Map/MapZoomOverlay.hpp"
#include "Editor/Map/MapZoom.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/Slider.hpp"

#include <chrono>
#include <format>
#include <print>
#include <source_location>

namespace {
namespace render = glacier::render;
using editor::MapZoom;
using editor::MapZoomOverlay;
using glacier::Rect;
using glacier::Vec2;

bool check() {
  using enum render::InputEventType;
  constexpr auto start = MapZoomOverlay::Clock::time_point{};
  constexpr Rect view{.x = 398, .y = 112, .width = 1029, .height = 745};
  constexpr Rect stock{.x = 398, .y = 112, .width = 17 * 48, .height = 13 * 48};
  constexpr Rect full{.x = -102, .y = -88, .width = 2400, .height = 2400};
  MapZoom zoom;
  MapZoomOverlay overlay;
  if (!overlay.ready()) {
    return false;
  }

  bool passed = true;
  const auto verify = [&](bool success, std::source_location site = std::source_location::current()) {
    if (!success) {
      std::println("MapZoomOverlayTest failed at line {}", site.line());
      passed = false;
    }
  };

  int requests{};
  overlay.zoomRequested.connect([&](int step) {
    ++requests;
    zoom.setStep(step);
  });
  const auto tick = [&](Rect map, int ms) {
    overlay.layout(view, map, zoom, false, start + std::chrono::milliseconds(ms));
  };
  const auto move = [&](Vec2 point, int ms) {
    return overlay.handleEvent({.type = MouseMove, .x = point.x, .y = point.y}, true, start + std::chrono::milliseconds(ms));
  };
  const auto press = [&](Vec2 point) {
    return overlay.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}, true);
  };
  const auto release = [&](Vec2 point) {
    return overlay.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}, true);
  };
  const auto click = [&](Vec2 point) {
    return press(point) && release(point);
  };
  const auto key = [&](render::InputEventType type) {
    return overlay.handleEvent({.type = type}, true);
  };
  const auto* slider = dynamic_cast<const glacier::Slider*>(overlay.form().widget("zoom"));
  const auto* percent = dynamic_cast<const glacier::Label*>(overlay.form().widget("percent"));
  if (slider == nullptr || percent == nullptr) {
    return false;
  }

  const auto point = [&](int step) {
    const auto track = slider->trackRect();
    const auto radius = slider->knobRect().width / 2;
    const auto ratio = static_cast<float>(step - MapZoom::MINIMUM) / static_cast<float>(MapZoom::MAXIMUM - MapZoom::MINIMUM);
    return slider->visualPoint({.x = glacier::util::lerp(track.x + radius, track.right() - radius, ratio), .y = track.y + 3});
  };
  const auto readout = [&] {
    return glacier::util::rectCenter(overlay.form().widget("readout")->geometry());
  };

  tick(stock, 0);
  verify(overlay.expanded());
  const auto panel = overlay.bounds();
  verify(panel.right() == view.right() && panel.y == view.y && panel.x >= stock.right());
  verify(overlay.form().geometry().x == overlay.grip().right() && panel.right() - overlay.form().geometry().right() == 8);
  verify(overlay.grip().x == panel.x && overlay.grip().width >= 24);
  verify(glacier::util::abs((MapZoomOverlay::radius(panel) / panel.height) - .45F) < .0001F);
  verify(!overlay.contains({.x = panel.x, .y = panel.bottom() - 1}));
  verify(overlay.contains({.x = panel.x, .y = panel.y + 1}));

  constexpr auto padding = glacier::StyleMetrics{}.framePaddingY;
  const auto canvas = Rect{.x = view.x, .y = view.y - padding, .width = view.width + padding, .height = view.height + padding};
  verify(MapZoomOverlay::dockMargins() == glacier::Margins{.left = padding, .bottom = padding});
  verify(MapZoomOverlay::viewportRect(canvas) == view);
  const auto frame = MapZoomOverlay::frameBounds(panel, canvas, 2);
  verify(frame.y == canvas.y && frame.right() == canvas.right() - 2);
  verify(frame.x == panel.x && frame.bottom() == panel.bottom());
  verify(MapZoomOverlay::frameBounds(panel, {}, 1) == panel);
  verify(!overlay.contains({.x = frame.x + 12, .y = frame.y}));

  const auto track = slider->trackRect();
  verify(slider->integralValues() && requests == 0 && percent->text() == "100%");
  for (int step = MapZoom::MINIMUM; step <= MapZoom::MAXIMUM; ++step) {
    verify(click(point(step)) && zoom.step() == step);
    verify(percent->text() == std::format("{}%", step * 25));
    tick(stock, 1);
    verify(slider->trackRect() == track);
  }

  verify(requests == MapZoom::MAXIMUM);
  zoom.setStep(5);
  tick(stock, 2);
  verify(requests == MapZoom::MAXIMUM && slider->value() == 5 && percent->text() == "125%");
  verify(press(readout()) && release({.x = 500, .y = 400}) && zoom.percent() == 125);
  verify(click(readout()) && zoom.percent() == 100);
  const auto grip = glacier::util::rectCenter(overlay.grip());
  verify(press(grip) && release(readout()) && overlay.expanded());

  // Crossing the scrollbar threshold must keep the drag and pointer mapping.
  auto reduced = view;
  reduced.width -= 14;
  verify(press(point(4)));
  verify(move(point(10), 2) && zoom.step() == 10);
  overlay.layout(reduced, full, zoom, false, start + std::chrono::milliseconds(2));
  verify(slider->isPressed() && slider->trackRect() == track);
  verify(move(point(13), 2) && zoom.step() == 13);
  verify(release(point(16)) && zoom.step() == 16);
  verify(click(readout()) && zoom.percent() == 100);
  verify(click(grip) && !overlay.expanded());
  const auto tab = overlay.bounds();
  verify(tab.right() == panel.right() && tab.width < panel.width);
  const auto joined = MapZoomOverlay::frameBounds(tab, canvas, 1);
  verify(joined.y == canvas.y && joined.right() == canvas.right() - 1);
  auto scrolling = tab;
  scrolling.x -= 14;
  const auto edge = MapZoomOverlay::frameBounds(scrolling, canvas, 1);
  verify(edge.y == canvas.y && edge.right() == scrolling.right());
  const auto center = glacier::util::rectCenter(tab);
  verify(!move({.x = 500, .y = 400}, 3));
  verify(move(center, 4));
  tick(stock, 3003);
  verify(!overlay.expanded());
  verify(!move({.x = 500, .y = 400}, 3004));
  verify(move(center, 3005));
  tick(stock, 6004);
  verify(!overlay.expanded());
  tick(stock, 6005);
  verify(overlay.expanded() && overlay.presentedBounds() == tab);
  tick(stock, 6095);
  verify(overlay.presentedBounds().width > tab.width && overlay.presentedBounds().width < panel.width);
  tick(stock, 6185);
  verify(overlay.presentedBounds() == panel);

  // An occupied corner shrinks automatically after the pointer leaves.
  verify(!move({.x = 500, .y = 400}, 6210));
  tick(full, 6210);
  verify(!overlay.expanded() && overlay.bounds() == tab);
  verify(click(center));
  tick(full, 6211);
  verify(overlay.expanded());
  verify(click(point(3)) && zoom.percent() == 75);
  verify(!move({.x = 500, .y = 400}, 6212));
  tick(full, 6212);
  verify(!overlay.expanded());
  verify(move(center, 6300));
  verify(!key(FocusLost));
  tick(full, 10000);
  verify(!overlay.expanded());
  verify(!overlay.handleEvent({.type = KeyTab}, false));
  verify(key(KeyTab) && overlay.expanded());
  verify(key(KeyRight) && zoom.percent() == 100);
  verify(key(KeyHome) && zoom.percent() == 25);
  verify(key(KeyEnd) && zoom.percent() == 400);
  verify(key(KeyEnter) && zoom.percent() == 100);
  verify(key(KeyEscape) && !overlay.expanded());
  verify(press(center));
  verify(release({.x = 500, .y = 400}) && !overlay.expanded());

  // In-progress strokes and scroll drags own every pointer release.
  overlay.layout(view, full, zoom, true);
  verify(!overlay.contains(center) && !press(center) && !release(center));
  tick(full, 10100);
  verify(!overlay.expanded());
  verify(click(center) && overlay.expanded());
  const auto direction = glacier::layoutDirection();
  const auto left = slider->trackRect().x;
  glacier::setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  tick(stock, 10200);
  verify(overlay.bounds() == panel && slider->trackRect().x > left && overlay.grip().x == panel.x);
  verify(point(1).x > point(16).x && click(point(5)) && zoom.percent() == 125);
  verify(key(KeyLeft) && zoom.percent() == 150);
  glacier::setLayoutDirection(direction);
  overlay.layout({.x = 10, .y = 10, .width = 140, .height = 210}, {.x = 10, .y = 10, .width = 16, .height = 16}, zoom, false);
  verify(overlay.expanded() && overlay.bounds().right() == 150 && overlay.bounds().height > panel.height);
  verify(overlay.contains(point(1)) && overlay.contains(point(16)) && overlay.contains(readout()));
  verify(click(point(7)) && zoom.percent() == 175);
  overlay.layout({.x = 10, .y = 10, .width = 30, .height = 20}, full, zoom, false);
  verify(!overlay.expanded() && overlay.bounds().width == 0);
  return passed;
}
} // namespace

int main() {
  return check() ? 0 : 1;
}
