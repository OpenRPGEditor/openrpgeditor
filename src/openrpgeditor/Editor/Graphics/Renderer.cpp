#include "Editor/Graphics/Renderer.hpp"

#include "Editor/Graphics/Shaders/SpriteShaders.hpp"
#include "Utils/Log.hpp"

#include <SDL3_shadercross/SDL_shadercross.h>

#include <algorithm>
#include <cstring>
#include <ranges>

namespace {
uint32_t packColor(const Color& color) {
  const Color::Rgb rgb = color.rgba();
  return Color::red(rgb) | (Color::green(rgb) << 8) | (Color::blue(rgb) << 16) | (Color::alpha(rgb) << 24);
}

SDL_GPUSampler* createSampler(SDL_GPUDevice* device, const SDL_GPUFilter filter, const SDL_GPUSamplerAddressMode addressMode) {
  SDL_GPUSamplerCreateInfo info{};
  info.min_filter = filter;
  info.mag_filter = filter;
  info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
  info.address_mode_u = addressMode;
  info.address_mode_v = addressMode;
  info.address_mode_w = addressMode;
  return SDL_CreateGPUSampler(device, &info);
}
} // namespace

Renderer::Renderer() {
#ifdef DEBUG
  constexpr bool debugMode = true;
#else
  constexpr bool debugMode = false;
#endif
  if (!SDL_ShaderCross_Init()) {
    APP_ERROR("Failed to initialize SDL_shadercross: {}", SDL_GetError());
    return;
  }

  m_device = SDL_CreateGPUDevice(SDL_ShaderCross_GetSPIRVShaderFormats(), debugMode, nullptr);
  if (!m_device) {
    APP_ERROR("Failed to create GPU device: {}", SDL_GetError());
    return;
  }

  m_vertexShader = std::make_unique<Shader>(m_device, kSpriteVertexSpirv, SDL_SHADERCROSS_SHADERSTAGE_VERTEX);
  m_fragmentShader = std::make_unique<Shader>(m_device, kSpriteFragmentSpirv, SDL_SHADERCROSS_SHADERSTAGE_FRAGMENT);
  m_vertexBuffer = std::make_unique<GpuBuffer>(m_device, SDL_GPU_BUFFERUSAGE_VERTEX);
  // Textures repeat unless they ask otherwise, as the editor has always sampled them
  for (const auto filter : {GpuTexture::Filter::Nearest, GpuTexture::Filter::Linear}) {
    for (const auto wrap : {GpuTexture::Wrap::Repeat, GpuTexture::Wrap::Clamp}) {
      m_samplers[static_cast<int>(filter)][static_cast<int>(wrap)] = createSampler(m_device, filter == GpuTexture::Filter::Nearest ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR,
                                                                                   wrap == GpuTexture::Wrap::Repeat ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE);
    }
  }

  constexpr uint32_t white = 0xFFFFFFFF;
  m_whiteTexture = std::make_unique<GpuTexture>(*this, 1, 1);
  m_whiteTexture->upload(&white);

  APP_INFO("Current GPU driver: {}", SDL_GetGPUDeviceDriver(m_device));
}

Renderer::~Renderer() {
  if (m_device) {
    SDL_WaitForGPUIdle(m_device);
    m_whiteTexture.reset();
    endFrame();

    // Anything still alive at this point is owned by something that outlives us, it'll find itself released
    for (GpuTexture* texture : m_textures) {
      texture->release();
    }
    m_textures.clear();

    for (const auto& pipeline : m_pipelines | std::views::values) {
      SDL_ReleaseGPUGraphicsPipeline(m_device, pipeline);
    }
    m_pipelines.clear();

    m_vertexBuffer.reset();
    m_vertexShader.reset();
    m_fragmentShader.reset();
    for (const auto& samplers : m_samplers) {
      for (SDL_GPUSampler* sampler : samplers) {
        SDL_ReleaseGPUSampler(m_device, sampler);
      }
    }
    SDL_DestroyGPUDevice(m_device);
  }
  SDL_ShaderCross_Quit();
}

SDL_GPUSampler* Renderer::sampler(const GpuTexture::Filter filter, const GpuTexture::Wrap wrap) const { return m_samplers[static_cast<int>(filter)][static_cast<int>(wrap)]; }

void Renderer::addTexture(GpuTexture* texture) { m_textures.insert(texture); }

void Renderer::retireTexture(GpuTexture* texture, std::unique_ptr<SDL_GPUTextureSamplerBinding> binding) {
  m_textures.erase(texture);
  m_retiredTextures.push_back(std::move(binding));
}

void Renderer::endFrame() {
  // SDL keeps the textures alive until any submitted work using them is done
  for (const auto& binding : m_retiredTextures) {
    SDL_ReleaseGPUTexture(m_device, binding->texture);
  }
  m_retiredTextures.clear();
}

SDL_GPUGraphicsPipeline* Renderer::pipelineFor(const SDL_GPUColorTargetBlendState& blendState) {
  for (const auto& [state, pipeline] : m_pipelines) {
    if (std::memcmp(&state, &blendState, sizeof(state)) == 0) {
      return pipeline;
    }
  }

  if (!*m_vertexShader || !*m_fragmentShader) {
    return nullptr;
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
  info.vertex_shader = m_vertexShader->handle();
  info.fragment_shader = m_fragmentShader->handle();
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

void Renderer::beginTarget(GpuTexture& target) {
  // Keep draws in the order they were issued
  if (!m_targets.empty()) {
    flush(m_targets.back());
  }
  m_targets.push_back({&target});
}

void Renderer::endTarget() {
  if (m_targets.empty()) {
    APP_ERROR("Renderer::endTarget() called without a matching beginTarget()");
    return;
  }
  flush(m_targets.back());
  m_targets.pop_back();
}

void Renderer::flushTargets() {
  for (auto& target : m_targets) {
    flush(target);
  }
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

void Renderer::fillRect(const RectF& rect, const Color& color) { addQuad(*m_whiteTexture, rect, 0.f, 0.f, 1.f, 1.f, packColor(color)); }

void Renderer::drawTexture(const GpuTexture& texture, const RectF& source, const RectF& target, const Color& tint) {
  const float width = texture.width();
  const float height = texture.height();
  if (width <= 0.f || height <= 0.f) {
    return;
  }
  addQuad(texture, target, source.x() / width, source.y() / height, source.right() / width, source.bottom() / height, packColor(tint));
}

void Renderer::drawTextureTiled(const GpuTexture& texture, const RectF& source, const RectF& target) {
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

void Renderer::addQuad(const GpuTexture& texture, const RectF& rect, const float u0, const float v0, const float u1, const float v1, const uint32_t color) {
  if (m_targets.empty()) {
    APP_ERROR("Trying to draw without a render target");
    return;
  }

  auto* pipeline = pipelineFor(m_blendState);
  if (!pipeline || !texture.isValid()) {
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

  const SDL_GPUTextureSamplerBinding& binding = texture.binding();
  if (!target.commands.empty() && target.commands.back().pipeline == pipeline && target.commands.back().binding.texture == binding.texture &&
      target.commands.back().binding.sampler == binding.sampler) {
    target.commands.back().vertexCount += 6;
  } else {
    target.commands.push_back({pipeline, binding, first, 6});
  }
}

void Renderer::flush(Target& target) {
  if ((target.commands.empty() && !target.clear) || !target.texture->isValid()) {
    return;
  }

  SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(m_device);
  bool hasVertices = false;
  if (!target.vertices.empty()) {
    SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
    hasVertices = m_vertexBuffer->upload(copyPass, target.vertices.data(), target.vertices.size() * sizeof(Vertex));
    SDL_EndGPUCopyPass(copyPass);
  }

  SDL_GPUColorTargetInfo colorTarget{};
  colorTarget.texture = target.texture->handle();
  colorTarget.load_op = target.clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
  colorTarget.clear_color = target.clearColor;
  colorTarget.store_op = SDL_GPU_STOREOP_STORE;
  SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer, &colorTarget, 1, nullptr);

  if (hasVertices) {
    const float uniforms[4]{2.f / target.texture->width(), 2.f / target.texture->height(), -1.f, -1.f};
    SDL_PushGPUVertexUniformData(commandBuffer, 0, uniforms, sizeof(uniforms));

    const SDL_GPUBufferBinding binding{m_vertexBuffer->handle(), 0};
    SDL_BindGPUVertexBuffers(renderPass, 0, &binding, 1);
    for (const auto& [pipeline, binding, firstVertex, vertexCount] : target.commands) {
      SDL_BindGPUGraphicsPipeline(renderPass, pipeline);
      SDL_BindGPUFragmentSamplers(renderPass, 0, &binding, 1);
      SDL_DrawGPUPrimitives(renderPass, vertexCount, 1, firstVertex, 0);
    }
  }

  SDL_EndGPURenderPass(renderPass);
  SDL_SubmitGPUCommandBuffer(commandBuffer);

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
