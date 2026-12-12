#include "Editor/Graphics/GpuBuffer.hpp"

#include "Editor/App/Log.hpp"

#include <algorithm>
#include <cstring>

GpuBuffer::GpuBuffer(SDL_GPUDevice* device, const SDL_GPUBufferUsageFlags usage)
: m_device(device)
, m_usage(usage) {}

GpuBuffer::~GpuBuffer() {
  SDL_ReleaseGPUBuffer(m_device, m_buffer);
  SDL_ReleaseGPUTransferBuffer(m_device, m_transferBuffer);
}

bool GpuBuffer::reserve(const uint32_t size) {
  if (size <= m_capacity) {
    return true;
  }

  // The old buffers stay alive until the GPU is done with them
  SDL_ReleaseGPUBuffer(m_device, m_buffer);
  SDL_ReleaseGPUTransferBuffer(m_device, m_transferBuffer);
  m_buffer = nullptr;
  m_transferBuffer = nullptr;
  m_capacity = 0;

  // Grow geometrically so we don't reallocate every time a few more quads get drawn
  const uint32_t capacity = std::max(size, 4096u) * 2;
  SDL_GPUBufferCreateInfo bufferInfo{};
  bufferInfo.usage = m_usage;
  bufferInfo.size = capacity;
  m_buffer = SDL_CreateGPUBuffer(m_device, &bufferInfo);

  SDL_GPUTransferBufferCreateInfo transferInfo{};
  transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transferInfo.size = capacity;
  m_transferBuffer = SDL_CreateGPUTransferBuffer(m_device, &transferInfo);

  if (!m_buffer || !m_transferBuffer) {
    APP_ERROR("Failed to create a {} byte GPU buffer: {}", capacity, SDL_GetError());
    return false;
  }
  m_capacity = capacity;
  return true;
}

bool GpuBuffer::upload(SDL_GPUCopyPass* copyPass, const void* data, const uint32_t size) {
  if (!reserve(size)) {
    m_size = 0;
    return false;
  }

  std::memcpy(SDL_MapGPUTransferBuffer(m_device, m_transferBuffer, true), data, size);
  SDL_UnmapGPUTransferBuffer(m_device, m_transferBuffer);

  const SDL_GPUTransferBufferLocation source{m_transferBuffer, 0};
  const SDL_GPUBufferRegion destination{m_buffer, 0, size};
  SDL_UploadToGPUBuffer(copyPass, &source, &destination, true);
  m_size = size;
  return true;
}
