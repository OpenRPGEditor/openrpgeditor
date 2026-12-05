#include <SDL3/SDL.h>
#include <SDL3/SDL_surface.h>
#include <stdbool.h>
#include <stdio.h>
#include <vector>

#if _WIN32
#define STBI_WINDOWS_UTF8
#endif

#include "Editor/Graphics/image_loader.h"
#include "Editor/Graphics/Renderer.hpp"
#include "Editor/Log.hpp"

#include <SDL3_image/SDL_image.h>
bool LoadTextureFromFile(const char* filename, SDL_GPUTexture** texture_ptr, int* width, int* height, Renderer* renderer) {
  const auto surface = IMG_Load(filename);
  if (!surface) {
    APP_ERROR("Failed to load image '{}': reason: {}\n", filename, SDL_GetError());
    return false;
  }
  const auto convertedSurface = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ABGR8888);
  SDL_DestroySurface(surface);
  if (!convertedSurface) {
    APP_ERROR("Failed to convert surface to ABGR8888 for image '{}': reason: {}\n", filename, SDL_GetError());
    return false;
  }
  const auto texture = renderer->createTexture(convertedSurface->w, convertedSurface->h);
  if (!texture) {
    SDL_DestroySurface(convertedSurface);
    APP_ERROR("Failed to create texture for image '{}': reason: {}\n", filename, SDL_GetError());
    return false;
  }
  // The GPU expects tightly packed rows
  if (convertedSurface->pitch != convertedSurface->w * 4) {
    std::vector<uint8_t> pixels(convertedSurface->w * convertedSurface->h * 4);
    SDL_ConvertPixels(convertedSurface->w, convertedSurface->h, convertedSurface->format, convertedSurface->pixels, convertedSurface->pitch, SDL_PIXELFORMAT_ABGR8888, pixels.data(),
                      convertedSurface->w * 4);
    renderer->uploadTexture(texture, pixels.data());
  } else {
    renderer->uploadTexture(texture, convertedSurface->pixels);
  }
  *width = convertedSurface->w;
  *height = convertedSurface->h;
  *texture_ptr = texture;
  SDL_DestroySurface(convertedSurface);
  return true;
}

bool LoadTextureFromMemory(const void* inData, int len, SDL_GPUTexture** texture_ptr, int* width, int* height, Renderer* renderer) {
  // int channels = 0;
  // unsigned char* data = stbi_load_from_memory(inData, len, width, height, &channels, 0);
  //
  // if (data == NULL) {
  //   fprintf(stderr, "Failed to load image: reason: %s\n", stbi_failure_reason());
  //   return false;
  // }
  //
  // return LoadTexturePriv(texture_ptr, width, height, renderer, channels, data);
  return false;
}
