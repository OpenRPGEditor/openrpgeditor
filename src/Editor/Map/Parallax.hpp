#ifndef ORE_EDITOR_MAP_PARALLAX_HPP
#define ORE_EDITOR_MAP_PARALLAX_HPP

#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace editor {
class Parallax {
  using Json = nlohmann::ordered_json;

  static bool enabled(const Json& source, const char* key) {
    const auto value = source.find(key);
    return value != source.end() && *value == true;
  }

  static double speed(const Json& source, const char* key) {
    const auto value = source.find(key);
    return value != source.end() && value->is_number_integer() ? value->get<double>() : 0.0;
  }

  std::filesystem::path m_path;
  std::string m_name;
  glacier::Image m_image;

public:
  [[nodiscard]] static std::string_view imageName(const Json& source, bool game) {
    const auto name = source.find("parallaxName");
    if (name == source.end() || !name->is_string() || (!game && !enabled(source, "parallaxShow"))) {
      return {};
    }

    return name->get_ref<const std::string&>();
  }

  // Return the first visible repeat. An editor pan moves the whole map, while a
  // game camera moves ordinary looping backgrounds at half the foreground rate.
  [[nodiscard]] static glacier::Rect firstTile(const Json& source, glacier::Rect map, glacier::Rect view, glacier::Size image, float zoom, bool game, std::uint64_t frame) {
    const auto name = imageName(source, game);
    const auto clip = glacier::util::rectClipWith(map, view);
    if (name.empty() || clip.width <= 0 || clip.height <= 0 || image.width <= 0 || image.height <= 0 || !(zoom > 0)) {
      return {};
    }

    const auto separator = name.find_last_of("/\\");
    const bool fixed = name.substr(separator == std::string_view::npos ? 0 : separator + 1).starts_with('!');
    const auto origin = [&](float edge, float start, float camera, float period, const char* loopKey, const char* speedKey) {
      const bool loop = enabled(source, loopKey);
      double offset = static_cast<double>(edge) - start;
      if (game) {
        constexpr double halfRate = 0.5;
        const double scrollRate = loop ? halfRate : 0.0;
        const double rate = fixed ? 1.0 : scrollRate;
        offset = (static_cast<double>(edge) - camera) + ((static_cast<double>(camera) - start) * rate);
        if (loop) {
          // Game_Map adds half the speed per tick before applying the camera rate.
          offset += static_cast<double>(frame) * speed(source, speedKey) * halfRate * rate * zoom;
        }
      }

      const double phase = std::fmod(offset, static_cast<double>(period));
      return edge - static_cast<float>(phase < 0 ? phase + period : phase);
    };

    const float width = image.width * zoom;
    const float height = image.height * zoom;
    return {.x = origin(clip.x, map.x, view.x, width, "parallaxLoopX", "parallaxSx"), .y = origin(clip.y, map.y, view.y, height, "parallaxLoopY", "parallaxSy"), .width = width, .height = height};
  }

  void invalidate() {
    m_path.clear();
    m_name.clear();
    m_image = {};
  }

  void paint(glacier::render::Renderer& renderer, const Json& source, const std::filesystem::path& mapPath, glacier::Rect map, glacier::Rect view, float zoom, bool game, std::uint64_t frame) {
    const auto name = imageName(source, game);
    if (m_path != mapPath || m_name != name) {
      m_path = mapPath;
      m_name = name;
      m_image = name.empty() ? glacier::Image{} : ResourceManager::instance()->loadParallaxImage(name);
    }

    if (m_image.isNull()) {
      return;
    }

    const auto tile = firstTile(source, map, view, {.width = static_cast<float>(m_image.width()), .height = static_cast<float>(m_image.height())}, zoom, game, frame);
    if (tile.width <= 0 || tile.height <= 0) {
      return;
    }

    const auto clip = glacier::util::rectClipWith(map, view);
    const auto columns = static_cast<int>(std::ceil((clip.right() - tile.x) / tile.width));
    const auto rows = static_cast<int>(std::ceil((clip.bottom() - tile.y) / tile.height));
    renderer.pushClipRect(clip);
    for (int row = 0; row < rows; ++row) {
      for (int column = 0; column < columns; ++column) {
        renderer.drawImage({.x = tile.x + (static_cast<float>(column) * tile.width), .y = tile.y + (static_cast<float>(row) * tile.height), .width = tile.width, .height = tile.height}, m_image);
      }
    }

    renderer.popClipRect();
  }
};
} // namespace editor

#endif
