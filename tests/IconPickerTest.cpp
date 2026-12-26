#include "Editor/Database/IconPicker.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/IconSheet.hpp"
#include "Editor/Database/RecordEditor.hpp"
#include "Editor/Database/RecordPickers.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>
#include <source_location>
#include <system_error>
#include <utility>
#include <vector>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <png.h>

namespace {
namespace fs = std::filesystem;
namespace render = glacier::render;
namespace util = glacier::util;
using editor::IconSheet;
using glacier::LayoutDirection;
using glacier::Rect;
using glacier::Vec2;

void check(bool passed, const std::source_location place = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "IconPickerTest line {}", place.line());
    std::quick_exit(EXIT_FAILURE);
  }
}

struct Fixture {
  fs::path root;

  explicit Fixture(fs::path folder)
  : root(std::move(folder)) {}

  Fixture(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

glacier::Image image(unsigned width, unsigned height) {
  return glacier::Image::fromRGBA8(width, height, std::vector<std::uint8_t>(static_cast<size_t>(width) * height * 4, 255));
}

bool sourceCells() {
  check(!IconSheet{}.contains(0));
  for (const int size : {32, 24, 16, 12, 8}) {
    const int width = (17 * size) + 3;
    const int height = (5 * size) + 2;
    const IconSheet sheet(image(width, height), size);
    check(sheet.columns() == 16 && sheet.rows() == 5);
    check(sheet.image().filter() == render::TextureFilter::Nearest);
    check(sheet.contains(0) && sheet.contains(79) && !sheet.contains(80) && !sheet.contains(-1));
    const auto cell = sheet.source(76);
    const auto pixels = static_cast<float>(size);
    const auto imageWidth = static_cast<float>(width);
    const auto imageHeight = static_cast<float>(height);
    check(util::abs((cell.x * imageWidth) - (12 * pixels)) < .001F && util::abs((cell.y * imageHeight) - (4 * pixels)) < .001F);
    check(util::abs((cell.width * imageWidth) - pixels) < .001F && util::abs((cell.height * imageHeight) - pixels) < .001F);
    check(sheet.source(80).width == 0 && sheet.source().right() < 1 && sheet.source().bottom() < 1);
  }

  const IconSheet shortSheet(image(32 * 3, 32 * 2), 0);
  check(shortSheet.columns() == 3 && shortSheet.contains(2) && !shortSheet.contains(3) && shortSheet.contains(16));
  check(shortSheet.source(16).x == 0 && shortSheet.source(16).y == .5F);
  return true;
}

bool exercisePicker(render::Renderer& renderer, const glacier::Theme& theme) {
  using enum render::InputEventType;
  editor::IconPicker picker;
  const IconSheet sheet(image(256, 512), 16);
  editor::CheckerboardButton preview;
  preview.setGeometry({.x = 12, .y = 12, .width = 72, .height = 72});
  const auto previewWidth = [&] {
    renderer.beginFrame(theme);
    preview.render(renderer, theme);
    renderer.endFrame(false);
    const auto& vertices = renderer.drawList().vertices;
    const auto source = sheet.source(76);
    for (size_t i = 0; i + 3 < vertices.size(); ++i) {
      const auto& first = vertices.at(i);
      const auto& last = vertices.at(i + 2);
      if (first.uv.x == source.x && first.uv.y == source.y && last.uv.x == source.right() && last.uv.y == source.bottom()) {
        return last.position.x - first.position.x;
      }
    }

    return 0.F;
  };

  preview.setImage(sheet.image(), sheet.source(76), sheet.previewScale());
  check(previewWidth() == 32);
  preview.setImage(sheet.image(), sheet.source(76));
  check(previewWidth() == 16);

  const Rect viewport{.x = 0, .y = 0, .width = 800, .height = 600};
  int accepted = 0;
  picker.accepted.connect([&] {
    ++accepted;
  });
  picker.setLayoutDirection(LayoutDirection::LeftToRight);
  picker.open(sheet, 76);
  picker.layout(viewport);
  check(picker.isOpen() && picker.selected() == 76);
  const auto* area = dynamic_cast<glacier::ScrollArea*>(picker.findChild("icons"));
  const auto* ok = dynamic_cast<glacier::PushButton*>(picker.findChild("ok"));
  const auto* cancel = dynamic_cast<glacier::PushButton*>(picker.findChild("cancel"));
  const auto* footer = dynamic_cast<glacier::Widget*>(picker.findChild("footer"));
  check(area != nullptr && area->contentWidget() != nullptr && ok != nullptr && cancel != nullptr && footer != nullptr);
  const auto drawSheet = [&] {
    renderer.beginFrame(theme);
    picker.render(renderer, theme);
    renderer.endFrame(false);
    const auto& vertices = renderer.drawList().vertices;
    for (size_t i = 0; i + 3 < vertices.size(); ++i) {
      const auto& first = vertices.at(i);
      const auto& last = vertices.at(i + 2);
      if (last.position.x - first.position.x == 512 && last.position.y - first.position.y == 1024 && first.uv.x == 0 && first.uv.y == 0 && last.uv.x == 1 && last.uv.y == 1) {
        return Rect{.x = first.position.x, .y = first.position.y, .width = 512, .height = 1024};
      }
    }

    return Rect{};
  };

  const auto click = [&](Vec2 point, int count = 1) {
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      picker.handle({.type = type, .x = point.x, .y = point.y, .button = 1, .clicks = count, .leftButtonHeld = type == MouseDown});
    }
  };

  for (const auto direction : {LayoutDirection::LeftToRight, LayoutDirection::RightToLeft}) {
    picker.setLayoutDirection(direction);
    const auto grid = drawSheet();
    check(grid.width == 512 && grid.height == 1024);
    check(footer->geometry().contains(util::rectCenter(ok->geometry())));
    const auto track = area->scrollbarTrackRect();
    check(track.width > 0 && (direction == LayoutDirection::LeftToRight ? track.x > grid.right() : track.right() < grid.x));
    click({.x = grid.x + (12.5F * 32), .y = grid.y + (4.5F * 32)});
    check(picker.selected() == 76);
    picker.handle({.type = KeyRight});
    check(picker.selected() == 77);
    picker.handle({.type = KeyDown});
    check(picker.selected() == 93);
    picker.handle({.type = KeyEnd});
    check(picker.selected() == 511 && area->scrollOffsetY() == area->maxScrollY());
    picker.handle({.type = KeyRight});
    check(picker.selected() == 511);
    picker.handle({.type = KeyHome});
    check(picker.selected() == 0 && area->scrollOffsetY() == 0);
    picker.handle({.type = KeyLeft});
    check(picker.selected() == 0);
    click({.x = grid.x + (15.5F * 32), .y = grid.y + 16});
    picker.handle({.type = KeyRight});
    check(picker.selected() == 15);
    picker.handle({.type = MouseWheel, .y = -1});
    check(area->scrollOffsetY() > 0);
    picker.handle({.type = MouseLeave});
    const float offset = area->scrollOffsetY();
    picker.handle({.type = MouseWheel, .y = -1});
    check(area->scrollOffsetY() == offset);
    picker.handle({.type = KeyHome});

    const auto thumb = util::rectCenter(area->scrollbarThumbRect());
    picker.handle({.type = MouseDown, .x = thumb.x, .y = thumb.y, .button = 1, .leftButtonHeld = true});
    check(area->isPressed());
    picker.handle({.type = MouseMove, .x = thumb.x, .y = track.bottom(), .leftButtonHeld = true});
    picker.handle({.type = MouseUp, .x = thumb.x, .y = track.bottom(), .button = 1});
    check(!area->isPressed() && area->scrollOffsetY() > 0 && picker.selected() == 0);
    picker.handle({.type = KeyHome});
    check(area->scrollOffsetY() == 0);
  }

  click(util::rectCenter(cancel->geometry()));
  check(!picker.isOpen() && accepted == 0);
  picker.open({}, 76);
  picker.layout(viewport);
  check(!ok->isEnabled() && !area->isVisible() && picker.selected() == -1);
  picker.handle({.type = KeyEnter});
  check(accepted == 0);
  picker.open(sheet, 511);
  picker.layout({.x = 0, .y = 0, .width = 410, .height = 320});
  check(area->scrollOffsetY() == area->maxScrollY());
  picker.layout(viewport);
  const auto grid = drawSheet();
  click({.x = grid.x + 16, .y = grid.bottom() - 16}, 2);
  check(!picker.isOpen() && accepted == 1 && picker.selected() == 496);
  return true;
}

bool exerciseRecord(bool mz) {
  using enum render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-icon-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  check(!ec && fs::create_directories(root / "data", ec));
  const Fixture fixture{root};
  check(fs::create_directories(root / "img/system", ec));
  const int size = mz ? 16 : 32;
  const auto pixels = image(size * 16, size * 6);
  png_image png{};
  png.version = PNG_IMAGE_VERSION;
  png.width = pixels.width();
  png.height = pixels.height();
  png.format = PNG_FORMAT_RGBA;
  const bool saved = png_image_write_to_file(&png, (root / "img/system/IconSet.png").string().c_str(), 0, pixels.rgba8().data(), 0, nullptr) != 0;
  png_image_free(&png);
  check(saved);
  const auto data = root / "data";
  std::ofstream(data / "System.json") << (mz ? R"({"advanced":{},"iconSize":16})" : R"({"iconSize":16})");
  std::ofstream(data / "Skills.json") << R"([null,{"id":1,"name":"Spark","iconIndex":76,"effects":[]}])";
  ResourceManager::instance()->setBasepath(root.string());
  editor::DatabasePages pages;
  pages.setDirectory(data);
  check(pages.select(2));
  editor::RecordEditor view(pages);
  editor::RecordPickers pickers(pages, view);
  view.setLayoutDirection(LayoutDirection::RightToLeft);
  view.setGeometry({.x = 0, .y = 0, .width = 710, .height = 625});
  view.setRecord("/1");
  auto* icon = dynamic_cast<editor::CheckerboardButton*>(view.findChild("iconIndex"));
  check(icon != nullptr && !icon->image().isNull());
  check(icon->source() == view.iconSheet().source(76) && icon->source().width == 1.F / 16);
  icon->click();
  check(pickers.isOpen());
  check(pickers.handle({.type = KeyRight}) && pickers.handle({.type = KeyEnter}));
  check(!pickers.isOpen() && pages.document().at(1).at("iconIndex") == 77);
  check(icon->source() == view.iconSheet().source(77));
  icon->click();
  check(pickers.handle({.type = KeyLeft}) && pickers.handle({.type = KeyEscape}));
  check(pages.document().at(1).at("iconIndex") == 77);
  check(pages.undo());
  view.refresh();
  check(icon->source() == view.iconSheet().source(76));
  if (mz) {
    check(pages.select(12) && pages.set("/iconSize", 8));
    check(pages.select(2));
    view.setRecord("/1");
    check(icon->source().width == 1.F / 32);
    check(icon->source() == view.iconSheet().source(76));
    pages.discard();
    view.refresh();
    check(icon->source().width == 1.F / 16);
  }

  return true;
}
} // namespace

int main() {
  const glacier::Application app("Icon picker test");
  render::Renderer renderer({.backend = render::BackendType::Null, .initialWidth = 800, .initialHeight = 600});
  const auto theme = glacier::Theme::glacier();
  return sourceCells() && exercisePicker(renderer, theme) && exerciseRecord(false) && exerciseRecord(true) ? 0 : 1;
}
