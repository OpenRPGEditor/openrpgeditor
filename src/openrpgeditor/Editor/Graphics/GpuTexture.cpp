#include "Editor/Graphics/GpuTexture.hpp"

#include "Editor/Graphics/Renderer.hpp"
#include "Utils/Log.hpp"

#include <SDL3/SDL_assert.h>

#include <cstring>

GpuTexture::GpuTexture(Renderer& renderer, const int width, const int height, const Format format, const bool renderTarget)
: m_renderer(&renderer)
, m_width(width)
, m_height(height)
, m_renderTarget(renderTarget) {
  m_renderer->addTexture(this);
  if (width <= 0 || height <= 0) {
    return;
  }

  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format == Format::BGRA8 ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  if (renderTarget) {
    // All of our pipelines are built for RGBA8 targets
    SDL_assert(format == Format::RGBA8);
    info.usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
  }
  info.width = width;
  info.height = height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;

  m_binding->texture = SDL_CreateGPUTexture(m_renderer->device(), &info);
  if (!m_binding->texture) {
    APP_ERROR("Failed to create {}x{} texture: {}", width, height, SDL_GetError());
    return;
  }
  m_binding->sampler = m_renderer->sampler(m_filter, m_wrap);

  if (renderTarget) {
    // Start out transparent rather than with whatever was in memory
    m_renderer->beginTarget(*this);
    m_renderer->clear();
    m_renderer->endTarget();
  }
}

GpuTexture::~GpuTexture() {
  if (m_renderer) {
    m_renderer->retireTexture(this, std::move(m_binding));
  }
}

void GpuTexture::release() {
  if (m_renderer && m_binding->texture) {
    SDL_ReleaseGPUTexture(m_renderer->device(), m_binding->texture);
  }
  *m_binding = {};
  m_renderer = nullptr;
}

void GpuTexture::setFilter(const Filter filter) {
  m_filter = filter;
  if (m_renderer) {
    m_binding->sampler = m_renderer->sampler(m_filter, m_wrap);
  }
}

void GpuTexture::setWrap(const Wrap wrap) {
  m_wrap = wrap;
  if (m_renderer) {
    m_binding->sampler = m_renderer->sampler(m_filter, m_wrap);
  }
}

void GpuTexture::upload(const void* pixels) {
  if (!m_renderer || !m_binding->texture) {
    return;
  }

  // Anything that's already been drawn with this texture needs to see the old contents
  m_renderer->flushTargets();

  SDL_GPUDevice* device = m_renderer->device();
  const uint32_t size = m_width * m_height * 4;
  SDL_GPUTransferBufferCreateInfo transferInfo{};
  transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transferInfo.size = size;
  SDL_GPUTransferBuffer* transferBuffer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
  std::memcpy(SDL_MapGPUTransferBuffer(device, transferBuffer, false), pixels, size);
  SDL_UnmapGPUTransferBuffer(device, transferBuffer);

  SDL_GPUTextureTransferInfo source{};
  source.transfer_buffer = transferBuffer;
  SDL_GPUTextureRegion destination{};
  destination.texture = m_binding->texture;
  destination.w = m_width;
  destination.h = m_height;
  destination.d = 1;

  SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(device);
  SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
  SDL_UploadToGPUTexture(copyPass, &source, &destination, false);
  SDL_EndGPUCopyPass(copyPass);
  SDL_SubmitGPUCommandBuffer(commandBuffer);
  SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
}
