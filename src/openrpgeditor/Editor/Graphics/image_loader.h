#ifndef IMAGE_LOADER_H_
#define IMAGE_LOADER_H_

#include <memory>

class GpuTexture;
class Renderer;

std::shared_ptr<GpuTexture> LoadTextureFromFile(const char* filename, Renderer& renderer);

#endif // IMAGE_LOADER
