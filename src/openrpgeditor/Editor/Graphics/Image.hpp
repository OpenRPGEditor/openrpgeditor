#pragma once

#include "Database/Globals.hpp"
#include "Editor/Graphics/Texture.hpp"

struct Image {
  enum class Mode {
    Battleback,
    Parallax,
    Picture,
    Title,
    Tileset,
    Animation,
    SVBattler,
    Window,
    Enemy,
    SVEnemy,
  };

  Image() = delete;

  // @p hue turns an enemy's hue by that many degrees, as the game does
  explicit Image(std::string_view imageName, Mode pickType, bool secondImage, int hue = 0);
  int imageWidth() const;
  int imageHeight() const;
  std::string imageName() const;

  explicit operator bool() const { return m_imageTexture.operator bool(); }
  const Texture& texture() const { return m_imageTexture; }

private:
  std::string m_imageName;
  Texture m_imageTexture;
};
