#include "Editor/Graphics/CellAnimation.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Graphics/HueRotation.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <png.h>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

constexpr int CELL_SIZE = 192;
constexpr int CELLS_PER_SHEET = 100;
constexpr int COLUMNS = 5;
constexpr int LAYER_COUNT = 16;

int number(const Json& field, int fallback = 0) {
  if (!field.is_number()) {
    return fallback;
  }

  const auto value = field.get<double>();
  return value >= -10000 && value <= 10000 ? static_cast<int>(value) : fallback;
}

int field(const Json& object, const char* key) {
  const auto it = object.find(key);
  return it == object.end() ? 0 : number(*it);
}

// Composite premultiplied sprite colors over an opaque preview background.
void blend(std::uint8_t* dest, const std::uint8_t* source, int opacity, int mode) {
  const int alpha = (source[3] * opacity + 127) / 255;
  if (!alpha) {
    return;
  }

  for (int channel = 0; channel < 3; ++channel) {
    const int src = source[channel];
    const int dst = dest[channel];
    int value = src;
    switch (mode) {
    case 1:
      value = src + dst;
      break;
    case 2:
      value = (src * dst + 127) / 255;
      break;
    case 3:
      value = src + dst - (src * dst + 127) / 255;
      break;
    }

    dest[channel] = static_cast<std::uint8_t>(glacier::util::min(255, (value * alpha + dst * (255 - alpha) + 127) / 255));
  }
}
} // namespace

bool CellAnimation::Sheet::load(const fs::path& project, std::string name, int hue) {
  if (!ResourceManager::validSheetName(name)) {
    return false;
  }

  std::ranges::replace(name, '\\', '/');
  auto path = project / "img" / "animations";
  std::error_code error;
  for (const auto& part : fs::path(name + ".png")) {
    path /= part;
    if (fs::is_symlink(path, error) || error) {
      return false;
    }
  }

  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  const std::unique_ptr<png_image, decltype(&png_image_free)> guard(&image, png_image_free);
  if (!png_image_begin_read_from_file(&image, path.string().c_str()) || image.width > 8192 || image.height > 8192 || image.width * image.height > 16 * 1024 * 1024) {
    return false;
  }

  image.format = PNG_FORMAT_RGBA;
  pixels.resize(PNG_IMAGE_SIZE(image));
  if (!png_image_finish_read(&image, nullptr, pixels.data(), 0, nullptr)) {
    return false;
  }

  width = static_cast<int>(image.width);
  height = static_cast<int>(image.height);
  if (hue) {
    rotateHue(pixels, hue);
  }

  return true;
}

bool CellAnimation::load(const fs::path& project, const Json& record) {
  if (animationType(record) != AnimationType::Cells) {
    return false;
  }

  const auto& frames = record["frames"];
  if (!frames.is_array() || frames.empty() || frames.size() > 10000) {
    return false;
  }

  CellAnimation next;
  const int position = field(record, "position");
  // Use a 48-pixel target centred in the preview, with head, centre and feet anchors.
  next.m_anchorY = position == 0 ? -24 : position == 2 ? 24 : 0;
  for (const auto& frame : frames) {
    if (!frame.is_array()) {
      return false;
    }

    auto& cells = next.m_frames.emplace_back();
    for (size_t layer = 0; layer < frame.size() && layer < LAYER_COUNT; ++layer) {
      const auto& data = frame[layer];
      if (!data.is_array() || data.empty()) {
        continue;
      }

      const int pattern = number(data[0], -1);
      if (pattern < 0) {
        continue;
      }

      if (data.size() < 8 || pattern >= 2 * CELLS_PER_SHEET) {
        return false;
      }

      const int sheet = pattern / CELLS_PER_SHEET;
      auto& bitmap = next.m_sheets[sheet];
      if (bitmap.pixels.empty()) {
        const auto name = record.find(sheet ? "animation2Name" : "animation1Name");
        const int hue = field(record, sheet ? "animation2Hue" : "animation1Hue");
        if (name == record.end() || !name->is_string() || name->empty() || !bitmap.load(project, name->get<std::string>(), hue)) {
          return false;
        }
      }

      const int scale = number(data[3]);
      const int opacity = glacier::util::clamp(number(data[6]), 0, 255);
      if (scale <= 0 || !opacity) {
        continue;
      }

      const bool flip = data[5].is_boolean() ? data[5].get<bool>() : number(data[5]) != 0;
      cells.push_back({pattern, number(data[1]), number(data[2]), scale / 100.f, number(data[4]) * std::numbers::pi_v<float> / 180, flip, opacity, number(data[7])});
    }
  }

  next.m_pixels.resize(Width * Height * 4);
  *this = std::move(next);
  return true;
}

void CellAnimation::draw(const Cell& cell, bool mirror) {
  const auto& sheet = m_sheets[cell.pattern / CELLS_PER_SHEET];
  const int sx = (cell.pattern % COLUMNS) * CELL_SIZE;
  const int sy = (cell.pattern % CELLS_PER_SHEET / COLUMNS) * CELL_SIZE;
  const int cx = Width / 2 + (mirror ? -cell.x : cell.x);
  const int cy = Height / 2 + m_anchorY + cell.y;
  const float angle = mirror ? -cell.rotation : cell.rotation;
  const float cosine = std::cos(angle);
  const float sine = std::sin(angle);
  const int radius = static_cast<int>(std::ceil((std::abs(cosine) + std::abs(sine)) * cell.scale * CELL_SIZE / 2));
  const int left = glacier::util::max(0, cx - radius);
  const int right = glacier::util::min(Width, cx + radius);
  const int top = glacier::util::max(0, cy - radius);
  const int bottom = glacier::util::min(Height, cy + radius);
  const float scaleX = (cell.flip != mirror ? -1.f : 1.f) / cell.scale;
  const float scaleY = 1.f / cell.scale;
  for (int y = top; y < bottom; ++y) {
    const float dy = y + .5f - cy;
    for (int x = left; x < right; ++x) {
      const float dx = x + .5f - cx;
      // Map destination pixel centres back into this one atlas cell.
      const float u = (cosine * dx + sine * dy) * scaleX + CELL_SIZE / 2;
      const float v = (cosine * dy - sine * dx) * scaleY + CELL_SIZE / 2;
      if (u < 0 || v < 0 || u >= CELL_SIZE || v >= CELL_SIZE) {
        continue;
      }

      const int sourceX = sx + static_cast<int>(u);
      const int sourceY = sy + static_cast<int>(v);
      if (sourceX >= sheet.width || sourceY >= sheet.height) {
        continue;
      }

      blend(m_pixels.data() + (y * Width + x) * 4, sheet.pixels.data() + (sourceY * sheet.width + sourceX) * 4, cell.opacity, cell.blend);
    }
  }
}

std::span<const std::uint8_t> CellAnimation::render(int index, glacier::Color background, bool mirror) {
  if (index < 0 || index >= frameCount()) {
    return {};
  }

  const auto color = background.toABGR32();
  for (size_t i = 0; i < m_pixels.size(); i += 4) {
    m_pixels[i] = static_cast<std::uint8_t>(color);
    m_pixels[i + 1] = static_cast<std::uint8_t>(color >> 8);
    m_pixels[i + 2] = static_cast<std::uint8_t>(color >> 16);
    m_pixels[i + 3] = 255;
  }

  for (const auto& cell : m_frames[index]) {
    draw(cell, mirror);
  }

  return m_pixels;
}
} // namespace editor
