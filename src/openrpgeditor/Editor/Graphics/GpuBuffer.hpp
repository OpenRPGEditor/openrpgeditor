#pragma once

#include <SDL3/SDL_gpu.h>

#include <cstdint>

/**
 * A GPU buffer along with the transfer buffer used to fill it. Both grow as needed and are cycled on upload, so the
 * buffer can be refilled while the GPU is still using its previous contents.
 */
class GpuBuffer {
public:
  GpuBuffer(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage);
  ~GpuBuffer();

  GpuBuffer(const GpuBuffer&) = delete;
  GpuBuffer& operator=(const GpuBuffer&) = delete;

  [[nodiscard]] SDL_GPUBuffer* handle() const { return m_buffer; }
  [[nodiscard]] uint32_t size() const { return m_size; }

  bool upload(SDL_GPUCopyPass* copyPass, const void* data, uint32_t size);

private:
  bool reserve(uint32_t size);

  SDL_GPUDevice* m_device{nullptr};
  SDL_GPUBufferUsageFlags m_usage{};
  SDL_GPUBuffer* m_buffer{nullptr};
  SDL_GPUTransferBuffer* m_transferBuffer{nullptr};
  uint32_t m_capacity{0};
  uint32_t m_size{0};
};
