#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <chrono>
#include <fstream>
#include <png.h>

namespace {
namespace fs = std::filesystem;

struct Folder {
  fs::path path;

  ~Folder() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

bool sheet(const fs::path& file) {
  png_image png{};
  png.version = PNG_IMAGE_VERSION;
  png.width = 96;
  png.height = 128;
  png.format = PNG_FORMAT_RGBA;
  std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(png), 255);
  const bool ok = png_image_write_to_file(&png, file.string().c_str(), false, pixels.data(), 0, nullptr);
  png_image_free(&png);
  return ok;
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-media-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (ec || !fs::create_directory(root, ec)) {
    return 1;
  }

  Folder fixture{root};
  auto images = root / "img/characters";
  auto sounds = root / "audio/se";
  if (!fs::create_directories(images / "Party/Pack", ec) || !fs::create_directories(sounds / "Town/Inn", ec)) {
    return 2;
  }

  if (!sheet(images / "Party/Pack/!$Solo.png") || !sheet(images / "Party/Pack/hero.v2.png") || !sheet(images / "Main.png")) {
    return 3;
  }

  for (auto name : {"Bell.wav", "Bell.ogg", "Bell.m4a", "Readme.txt"}) {
    std::ofstream(sounds / "Town/Inn" / name);
  }

  std::ofstream(sounds / "Main.ogg");
  fs::create_directory_symlink(sounds, images / "link", ec);
  ec.clear();
  fs::create_symlink(images / "Main.png", images / "link.png", ec);
  editor::MediaDirectory dir;
  dir.open(root / "img", "characters", "Party/Deleted/Missing", editor::MediaDirectory::Type::Image);
  if (dir.prefix() != "Party" || dir.entries().size() != 2 || !dir.enter("..") || dir.enter("..") || dir.entries().size() != 2 || dir.enter("link") || dir.enter("../audio")) {
    return 4;
  }

  dir.open(root / "img", "../audio", {}, editor::MediaDirectory::Type::Audio);
  if (!dir.entries().empty()) {
    return 5;
  }

  dir.open(root / "img", images.generic_string(), {}, editor::MediaDirectory::Type::Image);
  if (!dir.entries().empty()) {
    return 6;
  }

  dir.open(root / "audio", "se", "Town/Inn/Bell", editor::MediaDirectory::Type::Audio);
  if (dir.entries().size() != 2 || dir.entries()[1].key != "Town/Inn/Bell" || dir.entries()[1].path.extension() != ".ogg" || dir.available(images / "Main.png")) {
    return 7;
  }

  fs::create_directory_symlink(root / "img", root / "linked-img", ec);
  if (!ec) {
    dir.open(root / "linked-img", "characters", "Party/Pack/hero.v2", editor::MediaDirectory::Type::Image);
    if (dir.prefix() != "Party/Pack" || dir.entries().size() != 3) {
      return 23;
    }
  }

  glacier::Application app("Media directory");
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 1200, .initialHeight = 900});
  const glacier::Rect area{0, 0, 1200, 900};
  auto theme = glacier::Theme::glacier();
  ResourceManager::instance()->setBasepath(root.string());
  editor::ImagePicker image;
  editor::AudioPicker audio;
  auto draw = [&](glacier::Widget& picker) {
    renderer.beginFrame(theme);
    picker.render(renderer, theme);
    renderer.endFrame(false);
  };

  auto click = [&](glacier::ListWidget& list, int index, int count) {
    const auto point = glacier::util::rectCenter(list.rowRect(index));
    for (const auto kind : {MouseDown, MouseUp}) {
      glacier::render::InputEvent event{.type = kind, .x = point.x, .y = point.y, .button = 1};
      event.clicks = count;
      if (audio.isOpen()) {
        audio.handle(event, area);
      } else {
        image.handle(event);
      }
    }
  };

  image.openPair("characters", "characters", "Main", "Party/Pack/hero.v2");
  draw(image);
  auto* back = dynamic_cast<glacier::ListWidget*>(image.findChild("imageFiles"));
  auto* front = dynamic_cast<glacier::ListWidget*>(image.findChild("overlayFiles"));
  if (!back || !front || back->count() != 3 || back->cellText(1, 0) != "Party" || front->currentText() != "hero.v2" || front->cellText(1, 0) != "..") {
    return 8;
  }

  click(*back, 1, 1);
  if (image.selectedImage() != "Main" || back->currentText() != "Party") {
    return 9;
  }

  image.handle({.type = KeyEnter});
  if (!image.isOpen() || back->cellText(2, 0) != "Pack") {
    return 10;
  }

  click(*back, 2, 2);
  if (back->cellText(2, 0) != "!$Solo") {
    return 11;
  }

  click(*back, 2, 1);
  if (image.selectedImage() != "Party/Pack/!$Solo" || image.selectedImage2() != "Party/Pack/hero.v2") {
    return 12;
  }

  image.handle({.type = KeyLeft});
  image.handle({.type = KeyBackspace});
  if (back->cellText(1, 0) != "Party" || front->currentText() != "hero.v2" || image.selectedImage() != "Party/Pack/!$Solo") {
    return 13;
  }

  image.openCharacter({{"characterName", "Party/Pack/!$Solo"}});
  draw(image);
  auto* preview = dynamic_cast<editor::CheckerboardButton*>(image.findChild("imagePreview"));
  if (!preview || preview->source().width != 1.f / 3 || preview->source().height != .25f) {
    return 14;
  }

  image.open("characters", "Party/Deleted/Missing");
  if (image.selectedImage() != "Party/Deleted/Missing" || back->cellText(2, 0) != "Pack") {
    return 15;
  }

  bool invoked = false;
  image.open("characters", "../outside", [&](std::string_view) {
    invoked = true;
    return glacier::Image{};
  });

  if (invoked || image.selectedImage() != "../outside") {
    return 16;
  }

  image.setOpen(false);
  audio.open(editor::AudioCategory::Se, {{"name", "Main"}});
  draw(audio);
  auto* list = dynamic_cast<glacier::ListWidget*>(audio.findChild("audioFiles"));
  if (!list || list->count() != 3 || list->cellText(1, 0) != "Town") {
    return 17;
  }

  click(*list, 1, 1);
  if (audio.audio()["name"] != "Main") {
    return 18;
  }

  audio.handle({.type = KeyEnter}, area);
  click(*list, 2, 2);
  click(*list, 2, 1);
  if (audio.audio()["name"] != "Town/Inn/Bell" || list->currentText() != "Bell") {
    return 19;
  }

  audio.open(editor::AudioCategory::Se, audio.audio());
  if (list->currentText() != "Bell" || list->count() != 3) {
    return 20;
  }

  audio.handle({.type = KeyBackspace}, area);
  if (list->cellText(2, 0) != "Inn" || audio.audio()["name"] != "Town/Inn/Bell") {
    return 21;
  }

  audio.open(editor::AudioCategory::Se, {{"name", "Town/Deleted/Gone"}});
  if (list->cellText(2, 0) != "Inn" || audio.audio()["name"] != "Town/Deleted/Gone") {
    return 22;
  }
}
