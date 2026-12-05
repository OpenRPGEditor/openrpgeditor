#include "Editor/Graphics/Renderer.hpp"

#include "Editor/Graphics/Shaders/SpriteShaders.hpp"
#include "Editor/Log.hpp"

#include <SDL3/SDL_assert.h>

#include <algorithm>
#include <cstring>
#include <ranges>

namespace {
uint32_t packColor(const Color& color) {
  const Color::Rgb rgb = color.rgba();
  return Color::red(rgb) | (Color::green(rgb) << 8) | (Color::blue(rgb) << 16) | (Color::alpha(rgb) << 24);
}

SDL_GPUSampler* createSampler(SDL_GPUDevice* device, const SDL_GPUFilter filter) {
  SDL_GPUSamplerCreateInfo info{};
  info.min_filter = filter;
  info.mag_filter = filter;
  info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
  // The editor has always sampled textures with wrapping enabled so that tiled draws work without extra geometry
  info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
  info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
  info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
  return SDL_CreateGPUSampler(device, &info);
}
} // namespace

Renderer::Renderer(SDL_Window* window)
: m_window(window) {
#ifdef DEBUG
  constexpr bool debugMode = true;
#else
  constexpr bool debugMode = false;
#endif
  m_device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC | SDL_GPU_SHADERFORMAT_METALLIB, debugMode, nullptr);
  if (!m_device) {
    APP_ERROR("Failed to create GPU device: {}", SDL_GetError());
    return;
  }

  if (!SDL_ClaimWindowForGPUDevice(m_device, m_window)) {
    APP_ERROR("Failed to claim window for GPU device: {}", SDL_GetError());
    SDL_DestroyGPUDevice(m_device);
    m_device = nullptr;
    return;
  }

  // We present at most once per frame and the UI doesn't need to be throttled by the display
  if (SDL_WindowSupportsGPUPresentMode(m_device, m_window, SDL_GPU_PRESENTMODE_MAILBOX)) {
    SDL_SetGPUSwapchainParameters(m_device, m_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_MAILBOX);
  }

  if (!createShaders()) {
    return;
  }

  m_nearestSampler = createSampler(m_device, SDL_GPU_FILTER_NEAREST);
  m_linearSampler = createSampler(m_device, SDL_GPU_FILTER_LINEAR);

  constexpr uint32_t white = 0xFFFFFFFF;
  m_whiteTexture = createTexture(1, 1);
  uploadTexture(m_whiteTexture, &white);

  APP_INFO("Current GPU driver: {}", SDL_GetGPUDeviceDriver(m_device));
}

Renderer::~Renderer() {
  if (!m_device) {
    return;
  }

  SDL_WaitForGPUIdle(m_device);
  for (const auto& texture : m_textures | std::views::keys) {
    SDL_ReleaseGPUTexture(m_device, texture);
  }
  m_textures.clear();

  for (const auto& pipeline : m_pipelines | std::views::values) {
    SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
  }
  m_pipelines.clear();

  SDL_ReleaseGPUSampler(m_device, m_nearestSampler);
  SDL_ReleaseGPUSampler(m_device, m_linearSampler);
  SDL_ReleaseGPUShader(m_device, m_vertexShader);
  SDL_ReleaseGPUShader(m_device, m_fragmentShader);
  SDL_ReleaseWindowFromGPUDevice(m_device, m_window);
  SDL_DestroyGPUDevice(m_device);
}

SDL_GPUTextureFormat Renderer::swapchainFormat() const { return SDL_GetGPUSwapchainTextureFormat(m_device, m_window); }

bool Renderer::createShaders() {
  SDL_GPUShaderCreateInfo vertexInfo{};
  vertexInfo.entrypoint = "main";
  vertexInfo.stage = SDL_GPU_SHADERSTAGE_VERTEX;
  vertexInfo.num_uniform_buffers = 1;

  SDL_GPUShaderCreateInfo fragmentInfo{};
  fragmentInfo.entrypoint = "main";
  fragmentInfo.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
  fragmentInfo.num_samplers = 1;

  const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(m_device);
  if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
    vertexInfo.format = fragmentInfo.format = SDL_GPU_SHADERFORMAT_SPIRV;
    vertexInfo.code = kSpriteVertexSpirv;
    vertexInfo.code_size = sizeof(kSpriteVertexSpirv);
    fragmentInfo.code = kSpriteFragmentSpirv;
    fragmentInfo.code_size = sizeof(kSpriteFragmentSpirv);
  } else if (formats & SDL_GPU_SHADERFORMAT_DXBC) {
    vertexInfo.format = fragmentInfo.format = SDL_GPU_SHADERFORMAT_DXBC;
    vertexInfo.code = kSpriteVertexDxbc;
    vertexInfo.code_size = sizeof(kSpriteVertexDxbc);
    fragmentInfo.code = kSpriteFragmentDxbc;
    fragmentInfo.code_size = sizeof(kSpriteFragmentDxbc);
  }
#if defined(__APPLE__)
  else if (formats & SDL_GPU_SHADERFORMAT_METALLIB) {
    vertexInfo.format = fragmentInfo.format = SDL_GPU_SHADERFORMAT_METALLIB;
    vertexInfo.entrypoint = fragmentInfo.entrypoint = "main0";
    vertexInfo.code = kSpriteVertexMetallib;
    vertexInfo.code_size = sizeof(kSpriteVertexMetallib);
    fragmentInfo.code = kSpriteFragmentMetallib;
    fragmentInfo.code_size = sizeof(kSpriteFragmentMetallib);
  }
#endif

  if (!vertexInfo.code) {
    APP_ERROR("GPU driver {} doesn't support any of our shader formats", SDL_GetGPUDeviceDriver(m_device));
    return false;
  }

  m_vertexShader = SDL_CreateGPUShader(m_device, &vertexInfo);
  m_fragmentShader = SDL_CreateGPUShader(m_device, &fragmentInfo);
  if (!m_vertexShader || !m_fragmentShader) {
    APP_ERROR("Failed to create sprite shaders: {}", SDL_GetError());
    return false;
  }
  return true;
}

SDL_GPUGraphicsPipeline* Renderer::pipelineFor(const SDL_GPUColorTargetBlendState& blendState) {
  for (const auto& [state, pipeline] : m_pipelines) {
    if (std::memcmp(&state, &blendState, sizeof(state)) == 0) {
      return pipeline;
    }
  }

  SDL_GPUVertexBufferDescription bufferDesc{};
  bufferDesc.slot = 0;
  bufferDesc.pitch = sizeof(Vertex);
  bufferDesc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

  SDL_GPUVertexAttribute attributes[3]{};
  attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, x)};
  attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, u)};
  attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, color)};

  SDL_GPUColorTargetDescription colorTarget{};
  colorTarget.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  colorTarget.blend_state = blendState;

  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = m_vertexShader;
  info.fragment_shader = m_fragmentShader;
  info.vertex_input_state.vertex_buffer_descriptions = &bufferDesc;
  info.vertex_input_state.num_vertex_buffers = 1;
  info.vertex_input_state.vertex_attributes = attributes;
  info.vertex_input_state.num_vertex_attributes = 3;
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
  info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
  info.target_info.color_target_descriptions = &colorTarget;
  info.target_info.num_color_targets = 1;

  auto* pipeline = SDL_CreateGPUGraphicsPipeline(m_device, &info);
  if (!pipeline) {
    APP_ERROR("Failed to create graphics pipeline: {}", SDL_GetError());
    return nullptr;
  }
  m_pipelines.emplace_back(blendState, pipeline);
  return pipeline;
}

SDL_GPUTexture* Renderer::createTexture(const int width, const int height, const PixelFormat format, const bool renderTarget) {
  if (width <= 0 || height <= 0) {
    return nullptr;
  }

  // All of our pipelines are built for RGBA8 targets
  SDL_assert(!renderTarget || format == PixelFormat::RGBA8);

  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format == PixelFormat::BGRA8 ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  if (renderTarget) {
    info.usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
  }
  info.width = width;
  info.height = height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;

  auto* texture = SDL_CreateGPUTexture(m_device, &info);
  if (!texture) {
    APP_ERROR("Failed to create {}x{} texture: {}", width, height, SDL_GetError());
    return nullptr;
  }

  m_textures[texture] = {width, height, Filter::Linear};
  if (renderTarget) {
    // Start out transparent rather than with whatever was in memory
    beginTarget(texture);
    clear();
    endTarget();
  }
  return texture;
}

void Renderer::uploadTexture(SDL_GPUTexture* texture, const void* pixels) {
  const auto it = m_textures.find(texture);
  if (it == m_textures.end()) {
    return;
  }

  // Anything that's already been drawn with this texture needs to see the old contents
  for (auto& target : m_targets) {
    flush(target);
  }

  const auto& [width, height, filter] = it->second;
  const uint32_t size = width * height * 4;
  SDL_GPUTransferBufferCreateInfo transferInfo{};
  transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transferInfo.size = size;
  auto* transferBuffer = SDL_CreateGPUTransferBuffer(m_device, &transferInfo);
  std::memcpy(SDL_MapGPUTransferBuffer(m_device, transferBuffer, false), pixels, size);
  SDL_UnmapGPUTransferBuffer(m_device, transferBuffer);

  SDL_GPUTextureTransferInfo source{};
  source.transfer_buffer = transferBuffer;
  SDL_GPUTextureRegion destination{};
  destination.texture = texture;
  destination.w = width;
  destination.h = height;
  destination.d = 1;

  auto* commandBuffer = SDL_AcquireGPUCommandBuffer(m_device);
  auto* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
  SDL_UploadToGPUTexture(copyPass, &source, &destination, false);
  SDL_EndGPUCopyPass(copyPass);
  SDL_SubmitGPUCommandBuffer(commandBuffer);
  SDL_ReleaseGPUTransferBuffer(m_device, transferBuffer);
}

void Renderer::releaseTexture(SDL_GPUTexture* texture) {
  if (!texture || !m_textures.erase(texture)) {
    return;
  }

  // Make sure nothing pending still references the texture, SDL will keep it alive until submitted work is done
  for (auto& target : m_targets) {
    flush(target);
  }
  SDL_ReleaseGPUTexture(m_device, texture);
}

void Renderer::setTextureFilter(SDL_GPUTexture* texture, const Filter filter) {
  if (const auto it = m_textures.find(texture); it != m_textures.end()) {
    it->second.filter = filter;
  }
}

Renderer::Filter Renderer::textureFilter(SDL_GPUTexture* texture) const {
  const auto it = m_textures.find(texture);
  return it != m_textures.end() ? it->second.filter : Filter::Linear;
}

SDL_GPUSampler* Renderer::textureSampler(SDL_GPUTexture* texture) const {
  const auto it = m_textures.find(texture);
  if (it == m_textures.end()) {
    return nullptr;
  }
  return it->second.filter == Filter::Nearest ? m_nearestSampler : m_linearSampler;
}

int Renderer::textureWidth(SDL_GPUTexture* texture) const {
  const auto it = m_textures.find(texture);
  return it != m_textures.end() ? it->second.width : 0;
}

int Renderer::textureHeight(SDL_GPUTexture* texture) const {
  const auto it = m_textures.find(texture);
  return it != m_textures.end() ? it->second.height : 0;
}

void Renderer::beginTarget(SDL_GPUTexture* target) {
  // Keep draws in the order they were issued
  if (!m_targets.empty()) {
    flush(m_targets.back());
  }
  m_targets.push_back({target});
}

void Renderer::endTarget() {
  if (m_targets.empty()) {
    APP_ERROR("Renderer::endTarget() called without a matching beginTarget()");
    return;
  }
  flush(m_targets.back());
  m_targets.pop_back();
}

void Renderer::clear(const Color& color) {
  if (m_targets.empty()) {
    return;
  }

  // Clearing overwrites everything, so there's no point in drawing what's queued
  auto& target = m_targets.back();
  target.vertices.clear();
  target.commands.clear();
  target.clear = true;
  const Color::Rgb rgb = color.rgba();
  target.clearColor = {Color::red(rgb) / 255.f, Color::green(rgb) / 255.f, Color::blue(rgb) / 255.f, Color::alpha(rgb) / 255.f};
}

void Renderer::fillRect(const RectF& rect, const Color& color) { addQuad(m_whiteTexture, rect, 0.f, 0.f, 1.f, 1.f, packColor(color)); }

void Renderer::drawTexture(SDL_GPUTexture* texture, const RectF& source, const RectF& target, const Color& tint) {
  const float width = textureWidth(texture);
  const float height = textureHeight(texture);
  if (width <= 0.f || height <= 0.f) {
    return;
  }
  addQuad(texture, target, source.x() / width, source.y() / height, source.right() / width, source.bottom() / height, packColor(tint));
}

void Renderer::drawTextureTiled(SDL_GPUTexture* texture, const RectF& source, const RectF& target) {
  if (source.width() <= 0.f || source.height() <= 0.f) {
    return;
  }

  for (float y = 0.f; y < target.height(); y += source.height()) {
    const float h = std::min(source.height(), target.height() - y);
    for (float x = 0.f; x < target.width(); x += source.width()) {
      const float w = std::min(source.width(), target.width() - x);
      drawTexture(texture, RectF(source.x(), source.y(), w, h), RectF(target.x() + x, target.y() + y, w, h));
    }
  }
}

void Renderer::addQuad(SDL_GPUTexture* texture, const RectF& rect, const float u0, const float v0, const float u1, const float v1, const uint32_t color) {
  if (m_targets.empty()) {
    APP_ERROR("Trying to draw without a render target");
    return;
  }

  auto* pipeline = pipelineFor(m_blendState);
  if (!pipeline || !texture) {
    return;
  }

  auto& target = m_targets.back();
  const auto first = static_cast<uint32_t>(target.vertices.size());
  const float x0 = rect.left();
  const float y0 = rect.top();
  const float x1 = rect.right();
  const float y1 = rect.bottom();
  target.vertices.insert(target.vertices.end(), {
                                                    {x0, y0, u0, v0, color},
                                                    {x1, y0, u1, v0, color},
                                                    {x1, y1, u1, v1, color},
                                                    {x0, y0, u0, v0, color},
                                                    {x1, y1, u1, v1, color},
                                                    {x0, y1, u0, v1, color},
                                                });

  if (!target.commands.empty() && target.commands.back().pipeline == pipeline && target.commands.back().texture == texture) {
    target.commands.back().vertexCount += 6;
  } else {
    target.commands.push_back({pipeline, texture, first, 6});
  }
}

void Renderer::flush(Target& target) {
  if (target.commands.empty() && !target.clear) {
    return;
  }

  auto* commandBuffer = SDL_AcquireGPUCommandBuffer(m_device);
  SDL_GPUBuffer* vertexBuffer = nullptr;
  if (!target.vertices.empty()) {
    const auto size = static_cast<uint32_t>(target.vertices.size() * sizeof(Vertex));
    SDL_GPUTransferBufferCreateInfo transferInfo{};
    transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transferInfo.size = size;
    auto* transferBuffer = SDL_CreateGPUTransferBuffer(m_device, &transferInfo);
    std::memcpy(SDL_MapGPUTransferBuffer(m_device, transferBuffer, false), target.vertices.data(), size);
    SDL_UnmapGPUTransferBuffer(m_device, transferBuffer);

    SDL_GPUBufferCreateInfo bufferInfo{};
    bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bufferInfo.size = size;
    vertexBuffer = SDL_CreateGPUBuffer(m_device, &bufferInfo);

    SDL_GPUTransferBufferLocation source{transferBuffer, 0};
    SDL_GPUBufferRegion destination{vertexBuffer, 0, size};
    auto* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
    SDL_UploadToGPUBuffer(copyPass, &source, &destination, false);
    SDL_EndGPUCopyPass(copyPass);
    SDL_ReleaseGPUTransferBuffer(m_device, transferBuffer);
  }

  SDL_GPUColorTargetInfo colorTarget{};
  colorTarget.texture = target.texture;
  colorTarget.load_op = target.clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
  colorTarget.clear_color = target.clearColor;
  colorTarget.store_op = SDL_GPU_STOREOP_STORE;
  auto* renderPass = SDL_BeginGPURenderPass(commandBuffer, &colorTarget, 1, nullptr);

  if (vertexBuffer) {
    const float width = textureWidth(target.texture);
    const float height = textureHeight(target.texture);
    const float uniforms[4]{2.f / width, 2.f / height, -1.f, -1.f};
    SDL_PushGPUVertexUniformData(commandBuffer, 0, uniforms, sizeof(uniforms));

    const SDL_GPUBufferBinding binding{vertexBuffer, 0};
    SDL_BindGPUVertexBuffers(renderPass, 0, &binding, 1);
    for (const auto& [pipeline, texture, firstVertex, vertexCount] : target.commands) {
      SDL_BindGPUGraphicsPipeline(renderPass, pipeline);
      const SDL_GPUTextureSamplerBinding samplerBinding{texture, textureSampler(texture)};
      SDL_BindGPUFragmentSamplers(renderPass, 0, &samplerBinding, 1);
      SDL_DrawGPUPrimitives(renderPass, vertexCount, 1, firstVertex, 0);
    }
  }

  SDL_EndGPURenderPass(renderPass);
  SDL_SubmitGPUCommandBuffer(commandBuffer);
  if (vertexBuffer) {
    SDL_ReleaseGPUBuffer(m_device, vertexBuffer);
  }

  target.vertices.clear();
  target.commands.clear();
  target.clear = false;
}

SDL_GPUColorTargetBlendState Renderer::alphaBlend() {
  SDL_GPUColorTargetBlendState state{};
  state.enable_blend = true;
  state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
  state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  state.color_blend_op = SDL_GPU_BLENDOP_ADD;
  state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
  return state;
}

SDL_GPUColorTargetBlendState Renderer::customBlend(const SDL_GPUBlendFactor srcFactor, const SDL_GPUBlendFactor dstFactor, const SDL_GPUBlendOp op) {
  SDL_GPUColorTargetBlendState state{};
  state.enable_blend = true;
  state.src_color_blendfactor = state.src_alpha_blendfactor = srcFactor;
  state.dst_color_blendfactor = state.dst_alpha_blendfactor = dstFactor;
  state.color_blend_op = state.alpha_blend_op = op;
  return state;
}
