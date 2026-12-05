#include "Editor/Graphics/Texture.hpp"
#include "Editor/Application.hpp"
#include "Editor/Graphics/image_loader.h"

#include <iostream>

Texture::Texture(std::string_view filename) {
  SDL_GPUTexture* tmp = nullptr;
  if (LoadTextureFromFile(filename.data(), &tmp, &m_width, &m_height, App::APP->getWindow()->getRenderer())) {
    m_texture = tmp;
    setFilter(Nearest);
  } else {
    m_texture = nullptr;
  }
}

// Texture::Texture(const char* data, int length, int width, int height) {
//   SDL_GPUTexture* tmp = nullptr;
//   if (LoadTextureFromMemory(data, length, &tmp, &m_width, &m_height, App::APP->getWindow()->getRenderer())) {
//     m_texture = tmp;
//   } else {
//     m_texture = nullptr;
//   }
// }

void Texture::setFilter(FilterType filterType) {
  auto* renderer = App::APP->getWindow()->getRenderer();
  switch (filterType) {
  case Nearest:
    renderer->setTextureFilter(static_cast<SDL_GPUTexture*>(m_texture), Renderer::Filter::Nearest);
    break;
  case Linear:
    renderer->setTextureFilter(static_cast<SDL_GPUTexture*>(m_texture), Renderer::Filter::Linear);
    break;
  }
}
