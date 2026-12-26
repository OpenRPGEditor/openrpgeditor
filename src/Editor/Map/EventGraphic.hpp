#pragma once

#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <nlohmann/json.hpp>

namespace editor {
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

  void paintPreview(glacier::render::Renderer& renderer, const MapTiles& tiles, glacier::Rect cell, int frame) const {
    if (tileId > 0) {
      tiles.paint(renderer, cell, tileId, frame);
      return;
    }

    if (sheet.isNull()) {
      return;
    }

    const float zoom = cell.width / tiles.tileSize;
    const float width = sheet.width() * source.width * zoom;
    const float height = sheet.height() * source.height * zoom;
    const float shift = shiftY(tiles) * zoom;
    auto uv = source;
    uv.y += (direction - initialDirection) / 2 * uv.height;
    uv.x += ((pattern == 3 ? 1 : pattern) - initialPattern) * uv.width;
    renderer.drawImageRegion({cell.x + (cell.width - width) / 2, cell.bottom() - height - shift, width, height}, sheet, uv);
  }

  void paintJailed(glacier::render::Renderer& renderer, const MapTiles& tiles, glacier::Rect cell, bool selected) const {
    const float pixel = renderer.pixelSize();
    const auto snap = [pixel](float v) {
      return std::round(v / pixel) * pixel;
    };

    const float inset = 4.f * cell.width / tiles.tileSize;
    const float side = snap(cell.width - 2 * inset);
    const glacier::Rect box{snap(cell.x + inset), snap(cell.y + inset), side, side};
    const float radius = glacier::util::min(4.f, side / 4);
    const bool detailed = side >= 10 * pixel;
    renderer.drawRectFilled(box, glacier::Color::fromHex(selected ? 0x9c2222 : 0x000000, .5f), radius);
    if (cell.width >= 16 && (tileId > 0 || !sheet.isNull())) {
      renderer.pushClipRect(box.inset(glacier::Margins::uniform(detailed ? 3 * pixel : pixel)));
      if (tileId > 0) {
        tiles.paint(renderer, cell, tileId, 0);
      } else {
        // Keep the page's original frame size, including oversized !$ sheets.
        const float zoom = cell.width / tiles.tileSize;
        const float width = sheet.width() * source.width * zoom;
        const float height = sheet.height() * source.height * zoom;
        renderer.drawImageRegion({cell.x + (cell.width - width) / 2, cell.y + (cell.height - height) / 2, width, height}, sheet, source);
      }

      renderer.popClipRect();
    }

    const auto black = glacier::Color::fromHex(0x000000);
    const auto ring = [&](int offset, glacier::Color color) {
      const float distance = offset * pixel;
      renderer.drawRectBorderGradient(box.inset(glacier::Margins::uniform(distance)), color, color, pixel, glacier::util::max(0.f, radius - distance));
    };

    if (detailed) {
      ring(-2, black);
    }

    const auto gray = glacier::Color::fromHex(0x808080);
    ring(-1, detailed ? gray : black);
    const auto white = glacier::Color::fromHex(0xffffff);
    ring(0, white);
    if (detailed) {
      ring(1, gray);
      ring(2, black);
    }
  }
};
} // namespace editor
