#include "Editor/Graphics/CellAnimation.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <png.h>
#include <source_location>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

void check(bool result, std::source_location location = std::source_location::current()) {
  if (!result) {
    std::fprintf(stderr, "Cell animation check failed at line %u\n", location.line());
    std::exit(1);
  }
}

void sheet(const fs::path& path, bool alternate) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = 192;
  image.height = 192;
  image.format = PNG_FORMAT_RGBA;
  std::vector<std::uint8_t> rgba(PNG_IMAGE_SIZE(image));
  for (size_t pixel = 0; pixel < rgba.size() / 4; ++pixel) {
    const int channel = alternate ? 1 : pixel % 192 < 96 ? 0 : 2;
    rgba[pixel * 4 + channel] = 255;
    rgba[pixel * 4 + 3] = 255;
  }

  check(png_image_write_to_file(&image, path.string().c_str(), 0, rgba.data(), 0, nullptr));
  png_image_free(&image);
}

std::uint32_t pixel(std::span<const std::uint8_t> pixels, int x, int y) {
  const auto offset = ((y + editor::CellAnimation::HEIGHT / 2) * editor::CellAnimation::WIDTH + x + editor::CellAnimation::WIDTH / 2) * 4;
  return (pixels[offset] << 16) | (pixels[offset + 1] << 8) | pixels[offset + 2];
}
} // namespace

int main(int argc, char** argv) {
  if (argc == 2) {
    const fs::path root = argv[1];
    std::ifstream input(root / "data" / "Animations.json");
    const auto records = Json::parse(input, nullptr, false);
    check(records.is_array());
    int count = 0;
    for (const auto& record : records) {
      if (editor::animationType(record) != editor::AnimationType::Cells) {
        continue;
      }

      editor::CellAnimation animation;
      if (!animation.load(root, record)) {
        std::fprintf(stderr, "Could not open animation %d\n", record.value("id", -1));
        return 2;
      }

      check(!animation.render(animation.frameCount() / 2, glacier::Color{}).empty());
      ++count;
    }

    std::printf("Rendered %d cell animations\n", count);
    return count ? 0 : 1;
  }

  std::error_code ec;
  const auto scratch = fs::temp_directory_path(ec);
  check(!ec);
  const auto root = scratch / ("ore-cell-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  const auto images = root / "img" / "animations";
  check(fs::create_directories(images, ec));
  sheet(images / "First.png", false);
  sheet(images / "Second.png", true);
  Json record = Json::parse(R"({
    "position":1, "animation1Name":"First","animation2Name":"Second",
    "effectName":"Ignored",
    "frames":[[],[[0,0,0,100,0,0,255,0]],[[0,0,0,50,90,0,255,0]],
    [[0,0,0,100,0,1,255,0]],[[0,0,0,100,0,0,255,0],[100,0,0,100,0,0,128,1]],
    [[100,128,0,100,0,0,255,0]]]
  })",
                            nullptr, false);
  check(editor::animationType(nullptr) == editor::AnimationType::Unknown);
  check(editor::animationType(Json{{"effectName", "Hit"}}) == editor::AnimationType::Effekseer);
  check(editor::animationType(record) == editor::AnimationType::Cells);
  editor::CellAnimation animation;
  check(animation.load(root, record) && animation.frameCount() == 6);
  const auto black = glacier::Color::fromHex(0);
  check(animation.render(6, black).empty());
  check(pixel(animation.render(0, black), 0, 0) == 0);
  auto pixels = animation.render(1, black);
  check(pixel(pixels, -1, 0) == 0xff0000 && pixel(pixels, 1, 0) == 0x0000ff);
  pixels = animation.render(2, black);
  check(pixel(pixels, 0, -1) == 0xff0000 && pixel(pixels, 0, 1) == 0x0000ff && pixel(pixels, 49, 0) == 0);
  check(pixel(animation.render(3, black), -1, 0) == 0x0000ff);
  check(pixel(animation.render(4, black), -1, 0) == 0xff8000);
  check(pixel(animation.render(5, black), 128, 0) == 0x00ff00);
  check(pixel(animation.render(5, black, true), -128, 0) == 0x00ff00);
  record["animation1Hue"] = 120;
  check(animation.load(root, record) && pixel(animation.render(1, black), -1, 0) == 0x00ff00);
  record["animation2Name"] = "../Second";
  check(!animation.load(root, record));
  record["frames"] = "broken";
  check(!animation.load(root, record));
  fs::remove_all(root, ec);
  check(!ec);
}
