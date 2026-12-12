#ifndef IMAGE_LOADER_H_
#define IMAGE_LOADER_H_

#include <memory>

class GpuTexture;
class Renderer;

// @p hue turns the image's hue by that many degrees, as RPG Maker tints enemies
std::shared_ptr<GpuTexture> LoadTextureFromFile(const char* filename, Renderer& renderer, int hue = 0);

#endif // IMAGE_LOADER
