#ifndef IMAGE_LOADER_H_
#define IMAGE_LOADER_H_

class Renderer;
struct SDL_GPUTexture;

bool LoadTextureFromFile(const char* filename, SDL_GPUTexture** texture_ptr, int* width, int* height, Renderer* renderer);

bool LoadTextureFromMemory(const void* data, int length, SDL_GPUTexture** texture_ptr, int* width, int* height, Renderer* renderer);

#endif // IMAGE_LOADER
