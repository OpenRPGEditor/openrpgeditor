#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapPresetStore.hpp"
#include "Editor/Map/MapSampleDialog.hpp"
#include "Editor/Map/SaveMapPresetDialog.hpp"

#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <png.h>
#include <print>

namespace {
namespace fs = std::filesystem;

struct Fixture {
  fs::path path;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

std::vector<uint8_t> screenshot() {
  png_image png{};
  png.version = PNG_IMAGE_VERSION;
  png.width = 2;
  png.height = 1;
  png.format = PNG_FORMAT_RGBA;
  const uint8_t pixels[]{255, 0, 0, 255, 0, 255, 0, 255};
  size_t bytes{};
  if (!png_image_write_to_memory(&png, nullptr, &bytes, 0, pixels, 0, nullptr)) {
    return {};
  }

  std::vector<uint8_t> result(bytes);
  if (!png_image_write_to_memory(&png, result.data(), &bytes, 0, pixels, 0, nullptr)) {
    return {};
  }

  result.resize(bytes);
  return result;
}
} // namespace

#define CHECK(test)                                                                                                                                                                                    \
  if (const bool passed = static_cast<bool>(test); !passed) {                                                                                                                                          \
    std::println(stderr, "MapPresetTest:{}: {}", __LINE__, #test);                                                                                                                                     \
    return 1;                                                                                                                                                                                          \
  }

int main() {
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto base = fs::temp_directory_path(ec) / ("ore-preset-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  CHECK(!ec && fs::create_directory(base, ec));
  Fixture cleanup{base};
  const auto config = base / "settings";
  const auto folder = config / "presets/maps";
  editor::MapPresetStore store(config);
  auto map = editor::MapOperations::create(13, 10, 10001);
  map["displayName"] = "Forest";
  map["foreign"] = {{"retained", true}};
  const auto png = screenshot();
  CHECK(!png.empty() && store.entries().empty() && !fs::exists(config));
  CHECK(!store.save(map, "  ", "", true, png) && !store.save({}, "Name", "", true, png));
  CHECK(!store.save(map, "Name", "", true, {}) && !store.save(map, "Name", "", true, std::span(png).first(10)));
  CHECK(!fs::exists(config));
  constexpr glacier::Rect area{0, 0, 800, 600};
  const auto click = [&](auto& dialog, glacier::Widget* button) {
    const auto point = glacier::util::rectCenter(button->geometry());
    for (auto event : {MouseMove, MouseDown, MouseUp}) {
      dialog.handle({.type = event, .x = point.x, .y = point.y, .button = 1}, area);
    }
  };

  editor::SaveMapPresetDialog save(store);
  CHECK(!save.open(map, "Name", true, {}));
  CHECK(save.open(map, "Forest", true, png));
  save.layout(area);
  save.handle({.type = KeyEscape}, area);
  CHECK(!save.isOpen() && !fs::exists(config));
  CHECK(save.open(map, "Unsaved", true, png));
  save.layout(area);
  auto* cancel = dynamic_cast<glacier::Widget*>(save.findChild("cancel"));
  CHECK(cancel != nullptr);
  click(save, cancel);
  CHECK(!save.isOpen() && !fs::exists(config));

  CHECK(save.open(map, "", true, png));
  save.layout(area);
  auto* name = dynamic_cast<glacier::LineEdit*>(save.findChild("name"));
  auto* description = dynamic_cast<glacier::LineEdit*>(save.findChild("description"));
  auto* ok = dynamic_cast<glacier::PushButton*>(save.findChild("ok"));
  CHECK(name && description && ok && !ok->isEnabled());
  auto* nameLabel = dynamic_cast<glacier::Widget*>(save.findChild("nameLabel"));
  auto* detailLabel = dynamic_cast<glacier::Widget*>(save.findChild("descriptionLabel"));
  const auto* savePreview = dynamic_cast<glacier::Widget*>(save.findChild("preview"));
  CHECK(nameLabel != nullptr && detailLabel != nullptr && savePreview != nullptr);
  CHECK(nameLabel->geometry().right() <= name->geometry().x);
  constexpr glacier::Rect compact{.x = 10, .y = 12, .width = 530, .height = 360};
  save.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  save.layout(compact);
  CHECK(name->geometry().right() <= nameLabel->geometry().x && description->geometry().right() <= detailLabel->geometry().x);
  CHECK(savePreview->geometry().bottom() <= ok->geometry().y && savePreview->geometry().right() <= save.geometry().right());
  click(save, detailLabel);
  save.handle({.type = TextInput, .text = "Along the river"}, compact);
  CHECK(description->text() == "Along the river" && !ok->isEnabled());
  click(save, nameLabel);
  save.handle({.type = TextInput, .text = "森の道"}, compact);
  CHECK(ok->isEnabled());
  click(save, ok);
  CHECK(!save.isOpen() && save.result() == glacier::DialogCode::Accepted);
  const auto first = store.entries();
  CHECK(first.size() == 1 && first[0].name == "森の道" && first[0].description == "Along the river" && first[0].mz);
  CHECK(first.front().width == 13 && first.front().height == 10 && first.front().tilesetId == 10001);
  const auto loaded = store.load(first.front());
  CHECK(loaded && loaded->map == map && loaded->preview.width() == 2 && loaded->preview.height() == 1);
  const auto location = folder / first.front().id;
  CHECK(fs::is_regular_file(location / "map.json") && fs::is_regular_file(location / "metadata.json") && fs::is_regular_file(location / "preview.png"));
  editor::MapSampleDialog load(store);
  load.open();
  load.layout(area);
  CHECK(load.isOpen() && load.name() == "森の道" && load.map() == map);
  load.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  load.layout(compact);
  const auto* list = dynamic_cast<glacier::Widget*>(load.findChild("maps"));
  const auto* preview = dynamic_cast<glacier::Widget*>(load.findChild("preview"));
  const auto* details = dynamic_cast<glacier::Widget*>(load.findChild("description"));
  auto* accept = dynamic_cast<glacier::Widget*>(load.findChild("ok"));
  CHECK(list != nullptr && preview != nullptr && details != nullptr && accept != nullptr);
  CHECK(preview->geometry().right() <= list->geometry().x && details->isVisible() && details->geometry().bottom() <= accept->geometry().y);
  CHECK(details->geometry().width > preview->geometry().width && details->geometry().y >= list->geometry().bottom());
  const auto previewHeight = preview->geometry().height;
  click(load, accept);
  CHECK(!load.isOpen() && load.result() == glacier::DialogCode::Accepted && load.map() == map);
  load.open(base);
  load.layout(compact);
  CHECK(load.map().is_null() && !details->isVisible() && preview->geometry().height > previewHeight);
  load.layout(area);
  auto* library = dynamic_cast<glacier::PushButton*>(load.findChild("library"));
  CHECK(library && library->isEnabled());
  click(load, library);
  CHECK(load.name() == "森の道" && load.map() == map);
  auto* close = dynamic_cast<glacier::Widget*>(load.findChild("cancel"));
  CHECK(close != nullptr);
  click(load, close);
  CHECK(!load.isOpen() && load.result() == glacier::DialogCode::Rejected);
  CHECK(store.save(map, first.front().name, "", false, png) && store.entries().size() == 2);
  CHECK(store.save(map, "../../escape", "", false, png) && !fs::exists(config / "escape"));
  CHECK(!store.entries().front().mz);
  auto forged = first.front();
  forged.id = "../outside";
  CHECK(!store.load(forged));
  CHECK(fs::create_directory(folder / ".pending-map-123", ec));
  CHECK(store.entries().size() == 3);
  std::ofstream(location / "map.json") << editor::MapOperations::create(14, 10, 7);
  CHECK(!store.load(first.front()));
  std::ofstream(location / "map.json") << map;
  std::ofstream(location / "preview.png") << "incomplete";
  CHECK(!store.load(first.front()));
  std::ofstream(location / "metadata.json") << "[]";
  CHECK(store.entries().size() == 2 && !store.load(first.front()));
  CHECK(fs::create_directory(base / "alternate", ec));
  fs::create_directory_symlink(folder, base / "alternate/presets", ec);
  if (!ec) {
    editor::MapPresetStore unsafe(base / "alternate");
    CHECK(!unsafe.save(map, "x", "", false, png) && unsafe.entries().empty() && !fs::exists(folder / "maps"));
  }

  return 0;
}
