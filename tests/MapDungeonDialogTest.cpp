#include "Editor/Map/MapDungeonDialog.hpp"
#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

int main() {
  using enum glacier::render::InputEventType;
  editor::MapTiles tiles;
  auto image = [](unsigned w, unsigned h) {
    const std::vector<std::uint8_t> data(w * h * 4, 255);
    return glacier::Image::fromRGBA8(w, h, data);
  };

  editor::MapDungeonDialog dialog;
  const auto* form = dynamic_cast<glacier::JsonLayout*>(dialog.children().back().get());
  if (!form) {
    return 1;
  }

  int accepted = 0;
  dialog.accepted.connect([&] {
    ++accepted;
  });

  glacier::Rect area{0, 0, 800, 640};
  auto send = [&](glacier::render::InputEvent event) {
    dialog.handle(event, area);
    dialog.layout(area);
  };

  auto click = [&](glacier::Vec2 point) {
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      glacier::render::InputEvent event{.type = type};
      event.x = point.x;
      event.y = point.y;
      event.button = 1;
      event.leftButtonHeld = type == MouseDown;
      send(event);
    }
  };

  auto hit = [&](const char* id) {
    click(glacier::util::rectCenter(form->widget(id)->geometry()));
  };

  const auto center = [&](const char* id, int row, int column) {
    const auto grid = form->widget(id)->geometry().inset(glacier::Margins::uniform(4));
    return glacier::Vec2{.x = grid.x + (grid.width * (static_cast<float>(column) + .5F) / 8), .y = grid.y + (grid.height * (static_cast<float>(row) + .5F) / 3)};
  };

  const auto cell = [&](const char* id, int row, int column) {
    click(center(id, row, column));
  };

  dialog.open(tiles);
  dialog.layout(area);
  send({.type = KeyEnter});
  if (!dialog.isOpen() || accepted || form->widget("ok")->isEnabled()) {
    return 2;
  }

  send({.type = KeyEscape});
  if (dialog.isOpen()) {
    return 3;
  }

  for (int size : {48, 32, 24, 16}) {
    tiles.tileSize = size;
    tiles.images[3] = image(16 * size, 15 * size);
    tiles.images[4] = image(8 * size, 16 * size);
    for (float height : {640.f, 480.f, 400.f}) {
      area.height = height;
      dialog.open(tiles);
      dialog.layout(area);
      if (!dialog.isOpen() || dialog.maze() || dialog.margins() || dialog.wide() || dialog.roofTile() != 5888 || dialog.wallTile() != 6272 || dialog.floorTile() != 1552) {
        return 4;
      }

      if (form->widget("cancel")->geometry().bottom() > area.bottom() || form->widget("floors")->geometry().height <= 8) {
        return 5;
      }

      if (form->widget("floors")->geometry().width != form->widget("walls")->geometry().width) {
        return 13;
      }

      hit("maze");
      hit("rooms");
      if (dialog.maze()) {
        return 14;
      }

      hit("maze");
      hit("margins");
      hit("wide");
      if (!dialog.maze() || !dialog.margins() || !dialog.wide()) {
        return 6;
      }

      for (const auto* sheet : {"walls", "floors"}) {
        const auto start = center(sheet, 1, 5);
        for (const auto end : {glacier::Vec2{.x = 1, .y = 1}, center(sheet, 1, 6), start}) {
          send({.type = MouseDown, .x = start.x, .y = start.y, .button = 1});
          if (end == start) {
            send({.type = FocusLost});
          }

          send({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true});
          send({.type = MouseUp, .x = end.x, .y = end.y, .button = 1});
          if (dialog.roofTile() != 5888 || dialog.floorTile() != 1552) {
            return 15;
          }
        }
      }

      for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 8; ++col) {
          cell("walls", row, col);
          cell("floors", row, col);
          if (dialog.roofTile() != 5888 + 48 * (16 * row + col) || dialog.wallTile() != 6272 + 48 * (16 * row + col) || dialog.floorTile() != 1552 + 16 * row + col) {
            return 7;
          }
        }
      }

      send({.type = KeyHome});
      send({.type = KeyDown});
      send({.type = KeyRight});
      if (dialog.floorTile() != 1569) {
        return 8;
      }

      cell("walls", 1, 1);
      send({.type = KeyUp});
      send({.type = KeyLeft});
      if (dialog.roofTile() != 5888 || dialog.wallTile() != 6272) {
        return 9;
      }

      cell("walls", 1, 5);
      const bool maze = height != 480.F;
      if (!maze) {
        hit("rooms");
      }

      const int before = accepted;
      hit("ok");
      if (dialog.isOpen() || accepted != before + 1) {
        return 10;
      }

      const auto options = dialog.options(12345);
      if (options.maze != maze || !options.wide || !options.margins || options.seed != 12345 || options.roofTile != 6896 || options.wallTile != 7280 || options.floorTile != 1569 ||
          dialog.options(0).seed != 1) {
        return 16;
      }

      auto map = editor::MapOperations::create(49, 38);
      std::string error;
      if (!editor::DungeonGenerator::generate(map, options, error) || !std::ranges::contains(map.at("data"), nlohmann::ordered_json(options.floorTile))) {
        return 17;
      }
    }
  }

  tiles.images[3] = image(4, 4);
  dialog.open(tiles);
  dialog.layout(area);
  if (form->widget("ok")->isEnabled()) {
    return 11;
  }

  hit("cancel");
  if (dialog.isOpen() || accepted != 12) {
    return 12;
  }

  return 0;
}
