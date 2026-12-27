#include "Editor/Graphics/CellAnimation.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include <array>
#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <png.h>
#include <print>
#include <source_location>
#include <span>
#include <string>
#include <system_error>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

bool failed(bool success, const std::source_location& location = std::source_location::current()) {
  if (!success) {
    std::println(stderr, "Cell animation check failed at line {}", location.line());
  }

  return !success;
}

#define CHECK(expr)                                                                                                                                                                                    \
  if (failed(static_cast<bool>(expr))) {                                                                                                                                                               \
    return 1;                                                                                                                                                                                          \
  }

bool sheet(const fs::path& path, bool alternate) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = 192;
  image.height = 192;
  image.format = PNG_FORMAT_RGBA;
  std::vector<std::uint8_t> rgba(PNG_IMAGE_SIZE(image));
  for (std::size_t pixel = 0; pixel < rgba.size() / 4; ++pixel) {
    const std::size_t half = pixel % 192 < 96 ? 0U : 2U;
    const std::size_t channel = alternate ? 1U : half;
    rgba.at((pixel * 4) + channel) = 255;
    rgba.at((pixel * 4) + 3) = 255;
  }

  const bool saved = png_image_write_to_file(&image, path.string().c_str(), 0, rgba.data(), 0, nullptr) != 0;
  png_image_free(&image);
  return saved;
}

std::uint32_t pixel(std::span<const std::uint8_t> pixels, int offsetX, int offsetY) {
  using Animation = editor::CellAnimation;
  const int column = offsetX + (Animation::WIDTH / 2);
  const int row = offsetY + (Animation::HEIGHT / 2);
  if (row < 0 || row >= Animation::HEIGHT || column < 0 || column >= Animation::WIDTH) {
    return 0xffffffffU;
  }

  const auto offset = ((static_cast<std::size_t>(row) * Animation::WIDTH) + static_cast<std::size_t>(column)) * 4;
  if (offset + 3 > pixels.size()) {
    return 0xffffffffU;
  }

  const auto rgb = pixels.subspan(offset, 3);
  return (static_cast<std::uint32_t>(rgb.front()) << 16U) | (static_cast<std::uint32_t>(rgb.subspan(1).front()) << 8U) | rgb.back();
}

int checkCanvas(const fs::path& root) {
  using Animation = editor::CellAnimation;
  auto record = Json::parse(R"({
    "position":1, "animation2Name":"Second",
    "frames":[[],[[100,0,0,100,0,0,128,0]],[[100,0,0,100,0,0,128,1]]]
  })",
                            nullptr, false);
  Animation animation;
  CHECK(animation.load(root, record));
  constexpr auto base = glacier::Color::fromHex(0x202020);
  constexpr auto alternate = glacier::Color::fromHex(0x404040);
  auto pixels = animation.render(0, base, false, nullptr, {}, alternate);
  CHECK(pixel(pixels, 0, 0) == 0x202020 && pixel(pixels, 8, 0) == 0x404040);
  CHECK(pixel(pixels, 0, 8) == 0x404040 && pixel(pixels, 8, 8) == 0x202020);
  CHECK(pixel(pixels, 407, 311) == 0x202020);

  pixels = animation.render(1, base, false, nullptr, {}, alternate);
  CHECK(pixel(pixels, 0, 0) == 0x109010 && pixel(pixels, 8, 0) == 0x20a020);
  pixels = animation.render(2, base, false, nullptr, {}, alternate);
  CHECK(pixel(pixels, 0, 0) == 0x20a020 && pixel(pixels, 8, 0) == 0x40c040);
  std::bitset<Animation::LAYER_COUNT> hidden;
  hidden.set(0);
  pixels = animation.render(2, base, false, nullptr, hidden, alternate);
  CHECK(pixel(pixels, 0, 0) == 0x202020 && pixel(pixels, 8, 0) == 0x404040);
  pixels = animation.render(2, base);
  CHECK(pixel(pixels, 0, 0) == 0x20a020 && pixel(pixels, 8, 0) == 0x20a020);

  constexpr int height = 53;
  constexpr std::array<std::uint8_t, static_cast<std::size_t>(height) * 4> clear{};
  const Animation::Target target{.image = glacier::Image::fromRGBA8(1, height, clear), .flash = {}, .hidden = true};
  constexpr int center = Animation::HEIGHT / 2;
  CHECK(animation.anchorY(&target) == center);
  for (const int position : {0, 2, 3}) {
    record.at("position") = position;
    CHECK(animation.load(root, record));
    const int direction = position == 3 ? 0 : position - 1;
    CHECK(animation.anchorY() == center + (direction * 24));
    const int offset = (direction * height) / 2;
    CHECK(animation.anchorY(&target) == center + offset);
    pixels = animation.render(1, base, false, &target);
    CHECK(pixel(pixels, 0, offset - 96) == 0x109010 && pixel(pixels, 0, offset - 97) == 0x202020);
  }
  return 0;
}

int checkPlacementSheets(const fs::path& root) {
  editor::CellAnimation animation;
  auto record = Json::parse(R"({"animation1Name":"First","animation2Name":"Second","frames":[[]]})", nullptr, false);
  CHECK(animation.load(root, record));
  CHECK(!animation.sheets().front().isNull() && !animation.sheets().back().isNull());
  CHECK(animation.component(0) == nullptr);

  record.at("animation2Name") = "Missing";
  record.at("frames").front().push_back(Json::array({0, 0, 0, 100, 0, 0, 255, 0}));
  CHECK(animation.load(root, record));
  CHECK(!animation.sheets().front().isNull() && animation.sheets().back().isNull());
  record.at("frames").front().front().front() = 100;
  CHECK(!animation.load(root, record));
  CHECK(!animation.sheets().front().isNull() && animation.sheets().back().isNull());

  record.at("animation2Name") = "Second";
  record.at("animation1Name") = "../First";
  CHECK(animation.load(root, record));
  CHECK(animation.sheets().front().isNull() && !animation.sheets().back().isNull());
  return 0;
}

int checkSparseCells(const fs::path& root) {
  const auto record = Json::parse(R"({
    "position":1, "animation1Name":"First",
    "frames":[[[0]],[[0,12,4]],[[0,0,0,100,0,true]],[[0,0,0,100,0,0,0]],[[0,0,0,100,0,0,255,0]]]
  })",
                                  nullptr, false);
  editor::CellAnimation animation;
  CHECK(animation.load(root, record));
  const auto background = glacier::Color::fromHex(0x202020);
  CHECK(pixel(animation.render(0, background), -1, 0) == 0xff2020);
  CHECK(pixel(animation.render(1, background), 11, 4) == 0xff2020);
  CHECK(pixel(animation.render(2, background), -1, 0) == 0x2020ff);
  CHECK(pixel(animation.render(3, background), -1, 0) == 0x202020);
  CHECK(pixel(animation.render(4, background), -1, 0) == 0xff0000);
  return 0;
}

int checkSheets(const fs::path& root) {
  std::error_code ec;
  const auto images = root / "img" / "animations";
  CHECK(fs::create_directories(images, ec));
  CHECK(sheet(images / "First.png", false));
  CHECK(sheet(images / "Second.png", true));
  CHECK(checkCanvas(root) == 0);
  CHECK(checkPlacementSheets(root) == 0);
  CHECK(checkSparseCells(root) == 0);
  Json record = Json::parse(R"({
    "position":1, "animation1Name":"First","animation2Name":"Second",
    "effectName":"Ignored",
    "frames":[[],[[0,0,0,100,0,0,255,0]],[[0,0,0,50,90,0,255,0]],
    [[0,0,0,100,0,1,255,0]],[[0,0,0,100,0,0,255,0],[100,0,0,100,0,0,128,1]],
    [[100,128,0,100,0,0,255,0]]]
  })",
                            nullptr, false);
  CHECK(editor::animationType(nullptr) == editor::AnimationType::Unknown);
  CHECK(editor::animationType(Json{{"effectName", "Hit"}}) == editor::AnimationType::Effekseer);
  CHECK(editor::animationType(record) == editor::AnimationType::Cells);
  editor::CellAnimation animation;
  CHECK(animation.load(root, record) && animation.frameCount() == 6);
  const auto black = glacier::Color::fromHex(0);
  CHECK(animation.render(6, black).empty());
  CHECK(pixel(animation.render(0, black), 0, 0) == 0);
  auto pixels = animation.render(1, black);
  CHECK(pixel(pixels, -1, 0) == 0xff0000 && pixel(pixels, 1, 0) == 0x0000ff);
  pixels = animation.render(2, black);
  CHECK(pixel(pixels, 0, -1) == 0xff0000 && pixel(pixels, 0, 1) == 0x0000ff && pixel(pixels, 49, 0) == 0);
  CHECK(pixel(animation.render(3, black), -1, 0) == 0x0000ff);
  CHECK(pixel(animation.render(4, black), -1, 0) == 0xff8000);
  CHECK(pixel(animation.render(5, black), 128, 0) == 0x00ff00);
  CHECK(pixel(animation.render(5, black, true), -128, 0) == 0x00ff00);
  record.emplace("animation1Hue", 120);
  CHECK(animation.load(root, record) && pixel(animation.render(1, black), -1, 0) == 0x00ff00);
  record.at("animation2Name") = "../Second";
  CHECK(!animation.load(root, record));
  record.at("frames") = "broken";
  CHECK(!animation.load(root, record));
  return 0;
}
} // namespace

int main(int argc, char* const* argv) {
  if (argc == 2) {
    const fs::path root = argv[1];
    std::ifstream input(root / rpgm::files::projectRelative(rpgm::files::ANIMATIONS));
    const auto records = Json::parse(input, nullptr, false);
    CHECK(records.is_array());
    int count = 0;
    for (const auto& record : records) {
      if (editor::animationType(record) != editor::AnimationType::Cells) {
        continue;
      }

      editor::CellAnimation animation;
      if (!animation.load(root, record)) {
        std::println(stderr, "Could not open animation {}", record.value("id", -1));
        return 2;
      }

      CHECK(!animation.render(animation.frameCount() / 2, glacier::Color{}).empty());
      ++count;
    }

    std::println("Rendered {} cell animations", count);
    return count > 0 ? 0 : 1;
  }

  std::error_code ec;
  const auto scratch = fs::current_path(ec);
  CHECK(!ec);
  const auto root = scratch / ("ore-cell-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  CHECK(fs::create_directory(root, ec));
  const int result = checkSheets(root);
  fs::remove_all(root, ec);
  CHECK(!ec);
  return result;
}
