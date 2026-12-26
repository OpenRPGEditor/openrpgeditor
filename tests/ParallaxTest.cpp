#include "Editor/Map/Parallax.hpp"
#include "glacier/core/Types.hpp"
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <iostream>
#include <string_view>

int main() {
  using editor::Parallax;
  using glacier::Rect;
  constexpr Rect map{.x = -40, .y = -16, .width = 1200, .height = 600};
  constexpr Rect view{.x = 0, .y = 0, .width = 480, .height = 320};
  constexpr glacier::Size image{.width = 128, .height = 64};
  nlohmann::ordered_json source{{"parallaxName", "Sky "}, {"parallaxShow", false}, {"parallaxLoopX", true}, {"parallaxSx", 4}, {"parallaxLoopY", false}, {"parallaxSy", -2}};
  const auto first = [&](bool game, std::uint64_t frame, float zoom = 1.F) {
    return Parallax::firstTile(source, map, view, image, zoom, game, frame);
  };

  if (!Parallax::imageName(source, false).empty() || Parallax::imageName(source, true) != "Sky " || first(false, 60) != Rect{}) {
    std::cerr << "Show in editor must not affect the game or trim the filename.\n";
    return 1;
  }

  source.at("parallaxShow") = true;
  if (first(false, 60) != Rect{.x = -40, .y = -16, .width = 128, .height = 64} || first(false, 120, 0.5F) != Rect{.x = -40, .y = -16, .width = 64, .height = 32}) {
    std::cerr << "Editing must keep the image anchored and stationary at any zoom.\n";
    return 1;
  }

  if (first(true, 0) != Rect{.x = -20, .y = 0, .width = 128, .height = 64} || first(true, 60) != Rect{.x = -80, .y = 0, .width = 128, .height = 64} ||
      first(true, 60, 0.5F) != Rect{.x = -50, .y = 0, .width = 64, .height = 32}) {
    std::cerr << "Ordinary loop axes must scroll at half camera speed and a quarter of the configured speed per tick.\n";
    return 1;
  }

  source.at("parallaxName") = "Folder/!Ground";
  source.at("parallaxLoopY") = true;
  if (first(true, 0) != Rect{.x = -40, .y = -16, .width = 128, .height = 64} || first(true, 60) != Rect{.x = -32, .y = -20, .width = 128, .height = 64}) {
    std::cerr << "Map-locked backgrounds must wrap in both directions.\n";
    return 1;
  }

  source.at("parallaxLoopY") = false;
  if (first(true, 60) != Rect{.x = -32, .y = -16, .width = 128, .height = 64} || Parallax::firstTile(source, map, {.x = 1300, .y = 0, .width = 30, .height = 30}, image, 1, true, 0) != Rect{} ||
      first(true, 60, 0) != Rect{}) {
    std::cerr << "Disabled axes and empty views must not scroll.\n";
    return 1;
  }

  source.at("parallaxName") = nullptr;
  return first(true, 0) == Rect{} ? 0 : 1;
}
