#pragma once

#include "Editor/Map/EventGlow.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Transition.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"

#include <chrono>
#include <cmath>
#include <nlohmann/json.hpp>
#include <numbers>

namespace editor {
struct EventSelection {
  static constexpr int GLOW_RINGS = 4;
  static constexpr double PERIOD = 2.0;
  static constexpr float MINIMUM = .5F;

  [[nodiscard]] static float pulse(glacier::FrameClock::time_point time) {
    const double seconds = std::chrono::duration<double>(time.time_since_epoch()).count();
    const double angle = 2.0 * std::numbers::pi * std::fmod(seconds, PERIOD) / PERIOD;
    return glacier::util::lerp(MINIMUM, 1.F, static_cast<float>((std::sin(angle) + 1.0) * .5));
  }

  static float brightness(glacier::render::Renderer& renderer, bool selected) {
    return selected ? (pulse(renderer.frameTime()) - MINIMUM) * 1.5F : 0.F;
  }

  static void paint(glacier::render::Renderer& renderer, glacier::Rect cell) {
    const float pixel = renderer.pixelSize();
    const float intensity = pulse(renderer.frameTime());
    const float radius = glacier::util::min(4.F, cell.width * .25F);
    const auto ring = [&](float inset, glacier::Color color) {
      renderer.drawRectBorderGradient(cell.inset(glacier::Margins::uniform(inset)), color, color, pixel, glacier::util::max(0.F, radius - inset));
    };

    for (int step = GLOW_RINGS; step > 0; --step) {
      const float fade = static_cast<float>(GLOW_RINGS + 1 - step) / GLOW_RINGS;
      ring(-static_cast<float>(step) * pixel, glacier::Color::rgba(1.F, .12F, .08F, intensity * fade * fade));
    }

    // Only the tint and glow pulse. The selection remains legible on any tile.
    renderer.drawRectFilled(cell, glacier::Color::rgba(1.F, 0.F, 0.F, .14F * intensity), radius);
    ring(0.F, glacier::Color::fromHex(0x000000));
    ring(pixel, glacier::Color::fromHex(0xffffff));
    ring(2.F * pixel, glacier::Color::fromHex(0x000000));
  }
};

struct EventGraphic {
  glacier::Image sheet;
  glacier::Rect source{};
  int tileId{};
  bool objectCharacter{};
  bool stepping{};
  int animationWait{18};
  float animationCount{};
  int direction{2};
  int initialDirection{2};
  int initialPattern{1};
  int pattern{1};

  void tick(bool walking = false) {
    if (!walking && !stepping && pattern == initialPattern) {
      return;
    }

    animationCount += walking ? 1.5f : 1.f;
    if (animationCount >= animationWait) {
      animationCount = 0;
      pattern = walking || stepping ? (pattern + 1) % 4 : initialPattern;
    }
  }

  void reset() {
    pattern = initialPattern;
    animationCount = 0;
  }

  [[nodiscard]] int shiftY(const MapTiles& tiles) const {
    return objectCharacter || tileId > 0 ? 0 : tiles.characterShift;
  }

  static EventGraphic load(const nlohmann::ordered_json& page) {
    const auto it = page.find("image");
    auto graphic = it == page.end() ? EventGraphic{} : loadImage(*it);
    graphic.stepping = page.contains("stepAnime") && page["stepAnime"] == true;
    if (page.contains("moveSpeed") && page["moveSpeed"].is_number_integer()) {
      graphic.animationWait = (9 - glacier::util::clamp(page["moveSpeed"].get<int>(), 1, 6)) * 3;
    }

    return graphic;
  }

  static EventGraphic loadImage(const nlohmann::ordered_json& image) {
    EventGraphic result;
    if (!image.is_object()) {
      return result;
    }

    const auto number = [&](const char* name, int fallback) {
      const auto value = image.find(name);
      return value != image.end() && value->is_number_integer() ? value->get<int>() : fallback;
    };

    result.tileId = number("tileId", 0);
    if (result.tileId > 0 || !image.contains("characterName") || !image["characterName"].is_string()) {
      return result;
    }

    const auto& name = image["characterName"].get_ref<const std::string&>();
    if (name.empty() || !ResourceManager::validSheetName(name)) {
      return result;
    }

    const auto prefix = ResourceManager::characterPrefix(name);
    result.objectCharacter = prefix.contains('!');
    const bool single = prefix.contains('$');
    const int index = single ? 0 : number("characterIndex", 0);
    const int pattern = number("pattern", 1);
    const int direction = number("direction", 2);
    if (index < 0 || index > 7 || pattern < 0 || pattern > 2 || direction < 2 || direction > 8 || direction % 2) {
      return result;
    }

    result.initialDirection = result.direction = direction;
    result.initialPattern = result.pattern = pattern;
    const float columns = single ? 3.f : 12.f;
    const float rows = single ? 4.f : 8.f;
    result.source = {((index % 4) * 3 + pattern) / columns, ((index / 4) * 4 + direction / 2 - 1) / rows, 1.f / columns, 1.f / rows};
    result.sheet = ResourceManager::instance()->loadCharacterImage(name).withFilter(glacier::render::TextureFilter::Nearest);
    return result;
  }

  glacier::Rect paintPreview(glacier::render::Renderer& renderer, const MapTiles& tiles, glacier::Rect cell, int frame, bool selected = false) const {
    const float glow = EventSelection::brightness(renderer, selected);

    if (tileId > 0) {
      tiles.paint(renderer, cell, tileId, frame, glow);
      return cell;
    }

    if (sheet.isNull()) {
      return {};
    }

    const float zoom = cell.width / tiles.tileSize;
    const float width = sheet.width() * source.width * zoom;
    const float height = sheet.height() * source.height * zoom;
    const float shift = shiftY(tiles) * zoom;
    auto uv = source;
    uv.y += (direction - initialDirection) / 2 * uv.height;
    uv.x += ((pattern == 3 ? 1 : pattern) - initialPattern) * uv.width;
    const glacier::Rect bounds{.x = cell.x + ((cell.width - width) / 2), .y = cell.bottom() - height - shift, .width = width, .height = height};
    paintEventImage(renderer, glow, bounds, sheet, uv);
    return bounds;
  }

  void paintJailed(glacier::render::Renderer& renderer, const MapTiles& tiles, glacier::Rect cell, bool selected, float opacity = 1.F) const {
    const float glow = EventSelection::brightness(renderer, selected);

    const float pixel = renderer.pixelSize();
    const auto snap = [pixel](float v) {
      return std::round(v / pixel) * pixel;
    };

    const float inset = 4.f * cell.width / tiles.tileSize;
    const float side = snap(cell.width - 2 * inset);
    const glacier::Rect box{snap(cell.x + inset), snap(cell.y + inset), side, side};
    const float radius = glacier::util::min(4.f, side / 4);
    const bool detailed = side >= 10 * pixel;
    renderer.drawRectFilled(box, glacier::Color::rgba(selected ? EventSelection::pulse(renderer.frameTime()) : 0.F, 0.F, 0.F, .5F * opacity), radius);
    if (cell.width >= 16 && (tileId > 0 || !sheet.isNull())) {
      renderer.pushClipRect(box.inset(glacier::Margins::uniform(detailed ? 3 * pixel : pixel)));
      if (tileId > 0) {
        tiles.paint(renderer, cell, tileId, 0, glow, opacity);
      } else {
        // Keep the page's original frame size, including oversized !$ sheets.
        const float zoom = cell.width / tiles.tileSize;
        const float width = sheet.width() * source.width * zoom;
        const float height = sheet.height() * source.height * zoom;
        paintEventImage(renderer, glow, {.x = cell.x + ((cell.width - width) / 2), .y = cell.y + ((cell.height - height) / 2), .width = width, .height = height}, sheet, source, opacity);
      }

      renderer.popClipRect();
    }

    const auto black = glacier::Color::fromHex(0x000000, opacity);
    const auto ring = [&](int offset, glacier::Color color) {
      const float distance = offset * pixel;
      renderer.drawRectBorderGradient(box.inset(glacier::Margins::uniform(distance)), color, color, pixel, glacier::util::max(0.f, radius - distance));
    };

    if (detailed) {
      ring(-2, black);
    }

    const auto gray = glacier::Color::fromHex(0x808080, opacity);
    ring(-1, detailed ? gray : black);
    const auto white = glacier::Color::fromHex(0xffffff, opacity);
    ring(0, white);
    if (detailed) {
      ring(1, gray);
      ring(2, black);
    }
  }
};
} // namespace editor
