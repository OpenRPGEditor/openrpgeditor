#include "Editor/Graphics/Texture.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Graphics/image_loader.h"

Texture::Texture(std::string_view filename, const int hue)
: m_texture(LoadTextureFromFile(filename.data(), *App::APP->getRenderer(), hue)) {
  setFilter(Nearest);
}

void Texture::setFilter(FilterType filterType) {
  if (!m_texture) {
    return;
  }

  switch (filterType) {
  case Nearest:
    m_texture->setFilter(GpuTexture::Filter::Nearest);
    break;
  case Linear:
    m_texture->setFilter(GpuTexture::Filter::Linear);
    break;
  }
}
