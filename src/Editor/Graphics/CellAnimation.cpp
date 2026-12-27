#include "Editor/Graphics/CellAnimation.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Graphics/CheckerboardPattern.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <nlohmann/json_fwd.hpp>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace editor {
namespace {
namespace util = glacier::util;
using glacier::Color;
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

constexpr int CELL_SIZE = 192;
constexpr float HALF_CELL = CELL_SIZE / 2.F;
constexpr int CELLS_PER_SHEET = 100;
constexpr int COLUMNS = 5;
constexpr int PLACEHOLDER_SIZE = 48;

using Bounds = CellAnimation::Bounds;

constexpr std::ptrdiff_t pixelOffset(int column, int row, int width) {
  return ((static_cast<std::ptrdiff_t>(row) * width) + column) * 4;
}

Bounds pixelsInCell(const glacier::Image& image, int pattern) {
  const int width = static_cast<int>(image.width());
  const int height = static_cast<int>(image.height());
  const auto pixels = image.rgba8();
  const int left = (pattern % COLUMNS) * CELL_SIZE;
  const int top = (pattern % CELLS_PER_SHEET / COLUMNS) * CELL_SIZE;
  Bounds box{.left = CELL_SIZE, .top = CELL_SIZE};
  for (int row = 0; row < CELL_SIZE && row + top < height; ++row) {
    for (int column = 0; column < CELL_SIZE && column + left < width; ++column) {
      const auto offset = pixelOffset(column + left, row + top, width);
      if (pixels.subspan(static_cast<std::size_t>(offset), 4).back() == 0) {
        continue;
      }

      box.left = util::min(box.left, column);
      box.right = util::max(box.right, column + 1);
      box.top = util::min(box.top, row);
      box.bottom = util::max(box.bottom, row + 1);
    }
  }

  return box;
}

Bounds transformed(Bounds box, float scale, bool flip, float cosine, float sine) {
  Bounds area{.left = std::numeric_limits<int>::max(), .top = std::numeric_limits<int>::max(), .right = std::numeric_limits<int>::lowest(), .bottom = std::numeric_limits<int>::lowest()};
  for (const int column : {box.left, box.right}) {
    const float dx = (static_cast<float>(column) - HALF_CELL) * (flip ? -scale : scale);
    for (const int row : {box.top, box.bottom}) {
      const float dy = (static_cast<float>(row) - HALF_CELL) * scale;
      const float sampleX = (dx * cosine) - (dy * sine);
      const float sampleY = (dx * sine) + (dy * cosine);
      area.left = util::min(area.left, static_cast<int>(std::floor(sampleX)));
      area.top = util::min(area.top, static_cast<int>(std::floor(sampleY)));
      area.right = util::max(area.right, static_cast<int>(std::ceil(sampleX)));
      area.bottom = util::max(area.bottom, static_cast<int>(std::ceil(sampleY)));
    }
  }

  return area;
}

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
  const int alpha = ((source[3] * opacity) + 127) / 255;
  if (alpha == 0) {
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
      value = ((src * dst) + 127) / 255;
      break;
    case 3:
      value = src + dst - (((src * dst) + 127) / 255);
      break;
    default:
      break;
    }

    dest[channel] = static_cast<std::uint8_t>(util::min(255, ((value * alpha) + (dst * (255 - alpha)) + 127) / 255));
  }
}
} // namespace

const CellAnimation::Component* CellAnimation::component(std::size_t slot) const noexcept {
  if (slot >= m_components.size()) {
    return nullptr;
  }

  const auto& entry = m_components.at(slot);
  return entry ? &*entry : nullptr;
}

bool CellAnimation::load(const fs::path& project, const Json& record) {
  if (animationType(record) != AnimationType::Cells) {
    return false;
  }

  const auto& frames = record.at("frames");
  if (!frames.is_array() || frames.empty() || frames.size() > MAX_CELL_FRAMES) {
    return false;
  }

  // A blank frame still needs both sheets in the editor's pattern strip.
  // A missing sheet only invalidates a frame when a cell references it.
  CellAnimation next;
  for (std::size_t sheet = 0; sheet < next.m_sheets.size(); ++sheet) {
    const auto name = record.find(sheet == 0 ? "animation1Name" : "animation2Name");
    if (name == record.end() || !name->is_string()) {
      continue;
    }

    const auto& asset = name->get_ref<const std::string&>();
    if (asset.empty() || !ResourceManager::validSheetName(asset)) {
      continue;
    }

    const int hue = field(record, sheet == 0 ? "animation1Hue" : "animation2Hue");
    auto bitmap = ResourceManager::instance()->loadProjectImage(project / "img" / "animations", asset + ".png", hue);
    constexpr unsigned maxDimension = 8192;
    if (!bitmap.isNull() && bitmap.width() <= maxDimension && bitmap.height() <= maxDimension) {
      next.m_sheets.at(sheet) = std::move(bitmap);
    }
  }

  std::array<std::optional<Bounds>, static_cast<std::size_t>(CELLS_PER_SHEET) * 2> patterns;
  const int position = field(record, "position");
  // Head, centre, and feet are relative to the current battler's height.
  next.m_anchor = static_cast<int>(position == 2) - static_cast<int>(position == 0);
  for (const auto& frame : frames) {
    if (!frame.is_array()) {
      return false;
    }

    auto& cells = next.m_frames.emplace_back();
    for (std::size_t layer = 0; layer < frame.size() && layer < LAYER_COUNT; ++layer) {
      const auto& data = frame.at(layer);
      if (!data.is_array() || data.empty()) {
        continue;
      }

      const int pattern = number(data.at(0), -1);
      if (pattern < 0) {
        continue;
      }

      if (pattern >= 2 * CELLS_PER_SHEET) {
        return false;
      }

      const auto& bitmap = next.m_sheets.at(static_cast<std::size_t>(pattern / CELLS_PER_SHEET));
      if (bitmap.isNull()) {
        return false;
      }

      // Stock MV writes all eight fields. Preview sparse cells with ORE's
      // new-cell defaults without materializing omitted fields in the record.
      const auto value = [&data](std::size_t index, int fallback = 0) {
        return index < data.size() ? number(data.at(index)) : fallback;
      };

      const int scale = value(3, 100);
      const int opacity = util::clamp(value(6, 255), 0, 255);
      if (scale <= 0 || opacity == 0) {
        continue;
      }

      const bool flip = data.size() > 5 && (data.at(5).is_boolean() ? data.at(5).get<bool>() : value(5) != 0);
      auto& source = patterns.at(static_cast<std::size_t>(pattern));
      if (!source) {
        source = pixelsInCell(bitmap, pattern);
      }

      if (source->left >= source->right || source->top >= source->bottom) {
        continue;
      }

      const int offsetX = value(1);
      const int offsetY = value(2);
      const float zoom = static_cast<float>(scale) / 100.F;
      const float angle = static_cast<float>(value(4)) * std::numbers::pi_v<float> / 180.F;
      const float cosine = std::cos(angle);
      const float sine = std::sin(angle);
      const auto area = transformed(*source, zoom, flip, cosine, sine);
      const int index = next.frameCount() - 1;
      auto& component = next.m_components.at(layer);
      if (!component) {
        component = Component{.first = index, .end = index + 1, .area = {.left = offsetX + area.left, .top = offsetY + area.top, .right = offsetX + area.right, .bottom = offsetY + area.bottom}};
      } else {
        component->end = index + 1;
        component->area.left = util::min(component->area.left, offsetX + area.left);
        component->area.right = util::max(component->area.right, offsetX + area.right);
        component->area.top = util::min(component->area.top, offsetY + area.top);
        component->area.bottom = util::max(component->area.bottom, offsetY + area.bottom);
      }

      cells.push_back(
          {.slot = layer, .pattern = pattern, .x = offsetX, .y = offsetY, .scale = zoom, .cosine = cosine, .sine = sine, .flip = flip, .opacity = opacity, .blend = value(7, 1), .area = area});
    }
  }

  next.m_pixels.resize(static_cast<std::size_t>(WIDTH) * HEIGHT * 4);
  *this = std::move(next);
  return true;
}

void CellAnimation::draw(const Cell& cell, bool mirror, int originY) {
  const auto& sheet = m_sheets.at(static_cast<std::size_t>(cell.pattern / CELLS_PER_SHEET));
  const auto pixels = sheet.rgba8();
  const int sheetWidth = static_cast<int>(sheet.width());
  const int sheetHeight = static_cast<int>(sheet.height());
  const int sx = (cell.pattern % COLUMNS) * CELL_SIZE;
  const int sy = (cell.pattern % CELLS_PER_SHEET / COLUMNS) * CELL_SIZE;
  const int cx = (WIDTH / 2) + (mirror ? -cell.x : cell.x);
  const int cy = originY + cell.y;
  const float cosine = cell.cosine;
  const float sine = mirror ? -cell.sine : cell.sine;
  const int left = util::max(0, cx + (mirror ? -cell.area.right : cell.area.left));
  const int right = util::min(WIDTH, cx + (mirror ? -cell.area.left : cell.area.right));
  const int top = util::max(0, cy + cell.area.top);
  const int bottom = util::min(HEIGHT, cy + cell.area.bottom);
  const float scaleX = (cell.flip != mirror ? -1.F : 1.F) / cell.scale;
  const float scaleY = 1.F / cell.scale;
  for (int row = top; row < bottom; ++row) {
    const float dy = static_cast<float>(row - cy) + .5F;
    for (int column = left; column < right; ++column) {
      const float dx = static_cast<float>(column - cx) + .5F;
      // Map destination pixel centres back into this one atlas cell.
      const float sampleX = (((cosine * dx) + (sine * dy)) * scaleX) + HALF_CELL;
      const float sampleY = (((cosine * dy) - (sine * dx)) * scaleY) + HALF_CELL;
      if (sampleX < 0 || sampleY < 0 || sampleX >= CELL_SIZE || sampleY >= CELL_SIZE) {
        continue;
      }

      const int sourceX = sx + static_cast<int>(sampleX);
      const int sourceY = sy + static_cast<int>(sampleY);
      if (sourceX >= sheetWidth || sourceY >= sheetHeight) {
        continue;
      }

      blend(m_pixels.data() + pixelOffset(column, row, WIDTH), pixels.data() + pixelOffset(sourceX, sourceY, sheetWidth), cell.opacity, cell.blend);
    }
  }
}

void CellAnimation::drawTarget(const Target& target) {
  const auto pixels = target.image.rgba8();
  const int width = pixels.empty() ? PLACEHOLDER_SIZE : static_cast<int>(target.image.width());
  const int height = pixels.empty() ? PLACEHOLDER_SIZE : static_cast<int>(target.image.height());
  const int left = (WIDTH / 2) - (width / 2);
  const int top = (HEIGHT / 2) - (height / 2);
  const auto flash = target.flash.toABGR32();
  const auto placeholder = target.placeholder.toABGR32();
  const int alpha = static_cast<int>(flash >> 24U);
  for (int row = std::max(0, top); row < std::min(HEIGHT, top + height); ++row) {
    for (int column = std::max(0, left); column < std::min(WIDTH, left + width); ++column) {
      const auto offset = pixelOffset(column - left, row - top, width);
      const auto source = pixels.empty() ? pixels : pixels.subspan(static_cast<std::size_t>(offset), 4);
      std::array<std::uint8_t, 4> pixel{};
      for (int channel = 0; channel < 3; ++channel) {
        const auto shift = static_cast<unsigned>(channel) * 8U;
        const int base = pixels.empty() ? static_cast<int>((placeholder >> shift) & 255U) : source.subspan(static_cast<std::size_t>(channel)).front();
        const int tint = static_cast<int>((flash >> shift) & 255U);
        pixel.at(static_cast<std::size_t>(channel)) = static_cast<std::uint8_t>(((base * (255 - alpha)) + (tint * alpha) + 127) / 255);
      }

      pixel.back() = pixels.empty() ? static_cast<std::uint8_t>(placeholder >> 24U) : source.back();
      blend(m_pixels.data() + pixelOffset(column, row, WIDTH), pixel.data(), 255, 0);
    }
  }
}

int CellAnimation::anchorY(const Target* target) const noexcept {
  const int height = target != nullptr && !target->image.isNull() ? static_cast<int>(target->image.height()) : PLACEHOLDER_SIZE;
  return (HEIGHT / 2) + ((m_anchor * height) / 2);
}

std::span<const std::uint8_t> CellAnimation::render(int index, Color background, bool mirror, const Target* target, std::bitset<LAYER_COUNT> hidden, std::optional<Color> checker, float displayScale) {
  if (index < 0 || index >= frameCount()) {
    return {};
  }

  // Additive cells must blend with the same background the artist sees.
  // Sample in logical display coordinates so resizing never scales the checks.
  constexpr int stride = WIDTH * 4;
  std::array<std::uint8_t, stride> even{};
  std::array<std::uint8_t, stride> odd{};
  const auto base = background.toABGR32();
  const auto alternate = checker.value_or(background).toABGR32();
  const auto second = [displayScale](int coordinate) {
    const float center = (static_cast<float>(coordinate) + .5F) * displayScale;
    return std::fmod(center, 2.F * checkerboard::SIZE) >= checkerboard::SIZE;
  };

  const auto fill = [&](auto& line, bool phase) {
    auto output = line.begin();
    for (int column = 0; column < WIDTH; ++column) {
      const auto color = second(column) == phase ? base : alternate;
      *output++ = static_cast<std::uint8_t>(color);
      *output++ = static_cast<std::uint8_t>(color >> 8U);
      *output++ = static_cast<std::uint8_t>(color >> 16U);
      *output++ = 255;
    }
  };

  fill(even, false);
  fill(odd, true);
  auto pixels = m_pixels.begin();
  for (int row = 0; row < HEIGHT; ++row) {
    pixels = std::ranges::copy(second(row) ? odd : even, pixels).out;
  }

  if (target != nullptr && !target->hidden) {
    drawTarget(*target);
  }

  const int originY = anchorY(target);
  for (const auto& cell : m_frames.at(static_cast<std::size_t>(index))) {
    if (!hidden.test(cell.slot)) {
      draw(cell, mirror, originY);
    }
  }

  return m_pixels;
}
} // namespace editor
