#include <SDL3/SDL.h>
#include <SDL3/SDL_surface.h>
#include <stdbool.h>
#include <stdio.h>
#include <vector>

#if _WIN32
#define STBI_WINDOWS_UTF8
#endif

#include "Editor/Graphics/GpuTexture.hpp"
#include "Editor/Graphics/HueRotation.hpp"
#include "Editor/Graphics/image_loader.h"
#include "Utils/Log.hpp"

#include <SDL3_image/SDL_image.h>

std::shared_ptr<GpuTexture> LoadTextureFromFile(const char* filename, Renderer& renderer, const int hue) {
  const auto surface = IMG_Load(filename);
  if (!surface) {
    APP_ERROR("Failed to load image '{}': reason: {}\n", filename, SDL_GetError());
    return nullptr;
  }
  const auto convertedSurface = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ABGR8888);
  SDL_DestroySurface(surface);
  if (!convertedSurface) {
    APP_ERROR("Failed to convert surface to ABGR8888 for image '{}': reason: {}\n", filename, SDL_GetError());
    return nullptr;
  }
  auto texture = std::make_shared<GpuTexture>(renderer, convertedSurface->w, convertedSurface->h);
  if (!texture->isValid()) {
    SDL_DestroySurface(convertedSurface);
    APP_ERROR("Failed to create texture for image '{}': reason: {}\n", filename, SDL_GetError());
    return nullptr;
  }
  // The GPU expects tightly packed rows
  if (convertedSurface->pitch != convertedSurface->w * 4 || hue % 360 != 0) {
    std::vector<uint8_t> pixels(static_cast<size_t>(convertedSurface->w) * convertedSurface->h * 4);
    SDL_ConvertPixels(convertedSurface->w, convertedSurface->h, convertedSurface->format, convertedSurface->pixels, convertedSurface->pitch, SDL_PIXELFORMAT_ABGR8888, pixels.data(),
                      convertedSurface->w * 4);
    rotateHue(pixels, hue);
    texture->upload(pixels.data());
  } else {
    texture->upload(convertedSurface->pixels);
  }
  SDL_DestroySurface(convertedSurface);
  return texture;
}
