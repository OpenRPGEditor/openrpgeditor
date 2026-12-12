// Derived from Dear ImGui's imgui_impl_sdlgpu3.cpp, (c) 2014-2025 Omar Cornut and contributors, MIT License.
#include "Editor/Graphics/Backends/ImGuiRenderer.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <SDL3/SDL.h>

#include <backends/imgui_impl_sdlgpu3_shaders.h>

#include <cstring>

namespace ImGuiRenderer {
namespace {

// A viewport's vertices and indices
struct FrameBuffers {
  SDL_GPUBuffer* vertices{nullptr};
  SDL_GPUTransferBuffer* vertexTransfer{nullptr};
  Uint32 vertexSize{0};
  SDL_GPUBuffer* indices{nullptr};
  SDL_GPUTransferBuffer* indexTransfer{nullptr};
  Uint32 indexSize{0};
};

// Each viewport's
struct ViewportData {
  SDL_Window* window{nullptr};
  // Claimed for the device by the backend, rather than the editor
  bool claimed{false};
  FrameBuffers buffers;
};

struct Pipeline {
  SDL_GPUTextureFormat format{SDL_GPU_TEXTUREFORMAT_INVALID};
  SDL_GPUGraphicsPipeline* pipeline{nullptr};
};

struct Data {
  SDL_GPUDevice* device{nullptr};
  SDL_GPUTextureFormat mainFormat{SDL_GPU_TEXTUREFORMAT_INVALID};
  SDL_GPUShader* vertexShader{nullptr};
  SDL_GPUShader* fragmentShader{nullptr};
  ImVector<Pipeline> pipelines;
  SDL_GPUSampler* sampler{nullptr};
  SDL_GPUTransferBuffer* textureTransfer{nullptr};
  Uint32 textureTransferSize{0};
};

Data* backendData() { return ImGui::GetCurrentContext() ? static_cast<Data*>(ImGui::GetIO().BackendRendererUserData) : nullptr; }

ViewportData* viewportData(const ImGuiViewport* viewport) { return viewport ? static_cast<ViewportData*>(viewport->RendererUserData) : nullptr; }

SDL_Window* viewportWindow(const ImGuiViewport* viewport) { return SDL_GetWindowFromID(static_cast<SDL_WindowID>(reinterpret_cast<intptr_t>(viewport->PlatformHandle))); }

void releaseBuffers(FrameBuffers& buffers) {
  const Data* bd = backendData();
  SDL_ReleaseGPUBuffer(bd->device, buffers.vertices);
  SDL_ReleaseGPUBuffer(bd->device, buffers.indices);
  SDL_ReleaseGPUTransferBuffer(bd->device, buffers.vertexTransfer);
  SDL_ReleaseGPUTransferBuffer(bd->device, buffers.indexTransfer);
  buffers = {};
}

void resizeBuffer(SDL_GPUBuffer*& buffer, SDL_GPUTransferBuffer*& transfer, Uint32& size, const Uint32 newSize, const SDL_GPUBufferUsageFlags usage) {
  const Data* bd = backendData();
  // Released buffers are only freed by SDL once the GPU is done with them, there's no need to wait for it
  SDL_ReleaseGPUBuffer(bd->device, buffer);
  SDL_ReleaseGPUTransferBuffer(bd->device, transfer);

  // With some room, so the buffers aren't remade every time the UI grows a little
  size = newSize + newSize / 2;
  SDL_GPUBufferCreateInfo bufferInfo{};
  bufferInfo.usage = usage;
  bufferInfo.size = size;
  buffer = SDL_CreateGPUBuffer(bd->device, &bufferInfo);
  IM_ASSERT(buffer != nullptr && "Failed to create a GPU buffer, see SDL_GetError()");

  SDL_GPUTransferBufferCreateInfo transferInfo{};
  transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transferInfo.size = size;
  transfer = SDL_CreateGPUTransferBuffer(bd->device, &transferInfo);
  IM_ASSERT(transfer != nullptr && "Failed to create a GPU transfer buffer, see SDL_GetError()");
}

void createShaders() {
  Data* bd = backendData();
  const char* driver = SDL_GetGPUDeviceDriver(bd->device);

  SDL_GPUShaderCreateInfo vertexInfo{};
  vertexInfo.entrypoint = "main";
  vertexInfo.stage = SDL_GPU_SHADERSTAGE_VERTEX;
  vertexInfo.num_uniform_buffers = 1;

  SDL_GPUShaderCreateInfo fragmentInfo{};
  fragmentInfo.entrypoint = "main";
  fragmentInfo.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
  fragmentInfo.num_samplers = 1;

  if (std::strcmp(driver, "vulkan") == 0) {
    vertexInfo.format = fragmentInfo.format = SDL_GPU_SHADERFORMAT_SPIRV;
    vertexInfo.code = spirv_vertex;
    vertexInfo.code_size = sizeof(spirv_vertex);
    fragmentInfo.code = spirv_fragment;
    fragmentInfo.code_size = sizeof(spirv_fragment);
  } else if (std::strcmp(driver, "direct3d12") == 0) {
    vertexInfo.format = fragmentInfo.format = SDL_GPU_SHADERFORMAT_DXBC;
    vertexInfo.code = dxbc_vertex;
    vertexInfo.code_size = sizeof(dxbc_vertex);
    fragmentInfo.code = dxbc_fragment;
    fragmentInfo.code_size = sizeof(dxbc_fragment);
  }
#ifdef __APPLE__
  else {
    vertexInfo.entrypoint = fragmentInfo.entrypoint = "main0";
    vertexInfo.format = fragmentInfo.format = SDL_GPU_SHADERFORMAT_METALLIB;
    vertexInfo.code = metallib_vertex;
    vertexInfo.code_size = sizeof(metallib_vertex);
    fragmentInfo.code = metallib_fragment;
    fragmentInfo.code_size = sizeof(metallib_fragment);
  }
#endif
  bd->vertexShader = SDL_CreateGPUShader(bd->device, &vertexInfo);
  bd->fragmentShader = SDL_CreateGPUShader(bd->device, &fragmentInfo);
  IM_ASSERT(bd->vertexShader != nullptr && "Failed to create the vertex shader, see SDL_GetError()");
  IM_ASSERT(bd->fragmentShader != nullptr && "Failed to create the fragment shader, see SDL_GetError()");
}

// The pipeline for drawing to targets of a format, made the first time one is drawn to
SDL_GPUGraphicsPipeline* pipelineFor(const SDL_GPUTextureFormat format) {
  Data* bd = backendData();
  for (const Pipeline& pipeline : bd->pipelines) {
    if (pipeline.format == format) {
      return pipeline.pipeline;
    }
  }

  SDL_GPUVertexBufferDescription bufferDescription{};
  bufferDescription.slot = 0;
  bufferDescription.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
  bufferDescription.pitch = sizeof(ImDrawVert);

  SDL_GPUVertexAttribute attributes[3]{};
  attributes[0].location = 0;
  attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
  attributes[0].offset = offsetof(ImDrawVert, pos);
  attributes[1].location = 1;
  attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
  attributes[1].offset = offsetof(ImDrawVert, uv);
  attributes[2].location = 2;
  attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
  attributes[2].offset = offsetof(ImDrawVert, col);

  SDL_GPUColorTargetBlendState blend{};
  blend.enable_blend = true;
  blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
  blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
  blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
  blend.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B | SDL_GPU_COLORCOMPONENT_A;

  SDL_GPUColorTargetDescription target{};
  target.format = format;
  target.blend_state = blend;

  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = bd->vertexShader;
  info.fragment_shader = bd->fragmentShader;
  info.vertex_input_state.vertex_buffer_descriptions = &bufferDescription;
  info.vertex_input_state.num_vertex_buffers = 1;
  info.vertex_input_state.vertex_attributes = attributes;
  info.vertex_input_state.num_vertex_attributes = 3;
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
  info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
  info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
  info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
  info.target_info.color_target_descriptions = &target;
  info.target_info.num_color_targets = 1;

  SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(bd->device, &info);
  IM_ASSERT(pipeline != nullptr && "Failed to create the graphics pipeline, see SDL_GetError()");
  bd->pipelines.push_back({format, pipeline});
  return pipeline;
}

void createDeviceObjects() {
  Data* bd = backendData();
  // Bilinear, which ImGui's baked lines need
  SDL_GPUSamplerCreateInfo samplerInfo{};
  samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
  samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
  samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
  samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  samplerInfo.min_lod = -1000.f;
  samplerInfo.max_lod = 1000.f;
  samplerInfo.max_anisotropy = 1.f;
  bd->sampler = SDL_CreateGPUSampler(bd->device, &samplerInfo);
  IM_ASSERT(bd->sampler != nullptr && "Failed to create the sampler, see SDL_GetError()");
  createShaders();
  pipelineFor(bd->mainFormat);
}

void destroyTexture(ImTextureData* texture) {
  const Data* bd = backendData();
  if (auto* binding = reinterpret_cast<SDL_GPUTextureSamplerBinding*>(static_cast<intptr_t>(texture->GetTexID()))) {
    SDL_ReleaseGPUTexture(bd->device, binding->texture);
    IM_DELETE(binding);
  }
  texture->SetTexID(ImTextureID_Invalid);
  texture->SetStatus(ImTextureStatus_Destroyed);
}

void updateTexture(ImTextureData* texture) {
  Data* bd = backendData();
  if (texture->Status == ImTextureStatus_WantCreate) {
    IM_ASSERT(texture->TexID == ImTextureID_Invalid && texture->BackendUserData == nullptr);
    IM_ASSERT(texture->Format == ImTextureFormat_RGBA32);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<Uint32>(texture->Width);
    info.height = static_cast<Uint32>(texture->Height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* gpuTexture = SDL_CreateGPUTexture(bd->device, &info);
    IM_ASSERT(gpuTexture != nullptr && "Failed to create a texture, see SDL_GetError()");
    auto* binding = IM_NEW(SDL_GPUTextureSamplerBinding)();
    binding->texture = gpuTexture;
    binding->sampler = bd->sampler;
    texture->SetTexID(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(binding)));
  }

  if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates) {
    SDL_GPUTexture* gpuTexture = reinterpret_cast<SDL_GPUTextureSamplerBinding*>(static_cast<intptr_t>(texture->GetTexID()))->texture;
    // All of a new texture, which clears it, or the part ImGui changed
    const bool whole = texture->Status == ImTextureStatus_WantCreate;
    const int x = whole ? 0 : texture->UpdateRect.x;
    const int y = whole ? 0 : texture->UpdateRect.y;
    const int w = whole ? texture->Width : texture->UpdateRect.w;
    const int h = whole ? texture->Height : texture->UpdateRect.h;
    const Uint32 pitch = static_cast<Uint32>(w * texture->BytesPerPixel);
    const Uint32 size = pitch * static_cast<Uint32>(h);

    if (bd->textureTransferSize < size) {
      SDL_ReleaseGPUTransferBuffer(bd->device, bd->textureTransfer);
      SDL_GPUTransferBufferCreateInfo info{};
      info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
      info.size = bd->textureTransferSize = size + 1024;
      bd->textureTransfer = SDL_CreateGPUTransferBuffer(bd->device, &info);
      IM_ASSERT(bd->textureTransfer != nullptr && "Failed to create the texture transfer buffer, see SDL_GetError()");
    }

    // Cycled, as an earlier upload may still be reading it
    auto* dst = static_cast<unsigned char*>(SDL_MapGPUTransferBuffer(bd->device, bd->textureTransfer, true));
    for (int row = 0; row < h; row++) {
      std::memcpy(dst + static_cast<size_t>(row) * pitch, texture->GetPixelsAt(x, y + row), pitch);
    }
    SDL_UnmapGPUTransferBuffer(bd->device, bd->textureTransfer);

    SDL_GPUTextureTransferInfo source{};
    source.transfer_buffer = bd->textureTransfer;
    SDL_GPUTextureRegion region{};
    region.texture = gpuTexture;
    region.x = static_cast<Uint32>(x);
    region.y = static_cast<Uint32>(y);
    region.w = static_cast<Uint32>(w);
    region.h = static_cast<Uint32>(h);
    region.d = 1;
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(bd->device);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_UploadToGPUTexture(copy, &source, &region, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(commands);
    texture->SetStatus(ImTextureStatus_OK);
  }

  if (texture->Status == ImTextureStatus_WantDestroy && texture->UnusedFrames > 0) {
    destroyTexture(texture);
  }
}

void setupRenderState(ImDrawData* drawData, RenderState& state, SDL_GPUGraphicsPipeline* pipeline, SDL_GPUCommandBuffer* commandBuffer, SDL_GPURenderPass* renderPass, const FrameBuffers& buffers,
                      const Uint32 width, const Uint32 height) {
  state.sampler = state.defaultSampler;
  SDL_BindGPUGraphicsPipeline(renderPass, pipeline);
  if (drawData->TotalVtxCount > 0) {
    const SDL_GPUBufferBinding vertices{buffers.vertices, 0};
    const SDL_GPUBufferBinding indices{buffers.indices, 0};
    SDL_BindGPUVertexBuffers(renderPass, 0, &vertices, 1);
    SDL_BindGPUIndexBuffer(renderPass, &indices, sizeof(ImDrawIdx) == 2 ? SDL_GPU_INDEXELEMENTSIZE_16BIT : SDL_GPU_INDEXELEMENTSIZE_32BIT);
  }
  const SDL_GPUViewport viewport{0.f, 0.f, static_cast<float>(width), static_cast<float>(height), 0.f, 1.f};
  SDL_SetGPUViewport(renderPass, &viewport);

  // From ImGui's coordinates, the viewport's DisplayPos to DisplayPos + DisplaySize, to clip space
  struct {
    float scale[2];
    float translation[2];
  } transform{};
  transform.scale[0] = 2.f / drawData->DisplaySize.x;
  transform.scale[1] = 2.f / drawData->DisplaySize.y;
  transform.translation[0] = -1.f - drawData->DisplayPos.x * transform.scale[0];
  transform.translation[1] = -1.f - drawData->DisplayPos.y * transform.scale[1];
  SDL_PushGPUVertexUniformData(commandBuffer, 0, &transform, sizeof(transform));
}

// The buffers of the viewport the draw data is for
FrameBuffers& buffersFor(const ImDrawData* drawData) {
  ImGuiViewport* viewport = drawData->OwnerViewport ? drawData->OwnerViewport : ImGui::GetMainViewport();
  return viewportData(viewport)->buffers;
}

//-----------------------------------------------------------------------------
// Swapchains for ImGui's viewports
//-----------------------------------------------------------------------------

void createWindow(ImGuiViewport* viewport) {
  const Data* bd = backendData();
  auto* vd = IM_NEW(ViewportData)();
  vd->window = viewportWindow(viewport);
  vd->claimed = SDL_ClaimWindowForGPUDevice(bd->device, vd->window);
  if (vd->claimed) {
    // As the main window: windows are drawn once a frame, without waiting on each monitor's refresh in turn
    if (SDL_WindowSupportsGPUPresentMode(bd->device, vd->window, SDL_GPU_PRESENTMODE_MAILBOX)) {
      SDL_SetGPUSwapchainParameters(bd->device, vd->window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_MAILBOX);
    }
  }
  viewport->RendererUserData = vd;
}

void destroyWindow(ImGuiViewport* viewport) {
  if (auto* vd = viewportData(viewport)) {
    const Data* bd = backendData();
    releaseBuffers(vd->buffers);
    if (vd->claimed) {
      SDL_ReleaseWindowFromGPUDevice(bd->device, vd->window);
    }
    IM_DELETE(vd);
  }
  viewport->RendererUserData = nullptr;
}

void setWindowSize(ImGuiViewport*, ImVec2) {
  // SDL remakes the swapchain at the window's new size when it's next acquired
}

void renderWindow(ImGuiViewport* viewport, void*) {
  const Data* bd = backendData();
  const ViewportData* vd = viewportData(viewport);
  if (vd == nullptr || !vd->claimed) {
    return;
  }
  SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(bd->device);
  SDL_GPUTexture* swapchain = nullptr;
  Uint32 width = 0;
  Uint32 height = 0;
  // Not waited on: a window whose swapchain isn't ready skips this frame rather than holding up the others
  SDL_AcquireGPUSwapchainTexture(commandBuffer, vd->window, &swapchain, &width, &height);
  if (swapchain != nullptr) {
    ImDrawData* drawData = viewport->DrawData;
    // At the size the swapchain really is, as the window may have changed size or monitor since the frame began
    if (drawData->DisplaySize.x > 0.f && drawData->DisplaySize.y > 0.f) {
      drawData->FramebufferScale = ImVec2(static_cast<float>(width) / drawData->DisplaySize.x, static_cast<float>(height) / drawData->DisplaySize.y);
    }
    prepareDrawData(drawData, commandBuffer);
    SDL_GPUColorTargetInfo target{};
    target.texture = swapchain;
    target.clear_color = SDL_FColor{0.f, 0.f, 0.f, 1.f};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer, &target, 1, nullptr);
    renderDrawData(drawData, commandBuffer, renderPass, SDL_GetGPUSwapchainTextureFormat(bd->device, vd->window));
    SDL_EndGPURenderPass(renderPass);
  }
  SDL_SubmitGPUCommandBuffer(commandBuffer);
}

} // namespace

bool init(SDL_GPUDevice* device, SDL_Window* mainWindow) {
  ImGuiIO& io = ImGui::GetIO();
  IMGUI_CHECKVERSION();
  IM_ASSERT(io.BackendRendererUserData == nullptr && "Already initialized a renderer backend!");
  IM_ASSERT(device != nullptr && mainWindow != nullptr);

  auto* bd = IM_NEW(Data)();
  bd->device = device;
  bd->mainFormat = SDL_GetGPUSwapchainTextureFormat(device, mainWindow);
  io.BackendRendererUserData = bd;
  io.BackendRendererName = "OpenRPGEditor SDL_GPU";
  io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasViewports;

  // The main window, which the editor claimed and draws, has buffers of its own like the others
  auto* vd = IM_NEW(ViewportData)();
  vd->window = mainWindow;
  vd->claimed = false;
  ImGui::GetMainViewport()->RendererUserData = vd;

  ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
  platform.Renderer_CreateWindow = createWindow;
  platform.Renderer_DestroyWindow = destroyWindow;
  platform.Renderer_SetWindowSize = setWindowSize;
  platform.Renderer_RenderWindow = renderWindow;
  return true;
}

void shutdown() {
  Data* bd = backendData();
  IM_ASSERT(bd != nullptr && "No renderer backend to shut down, or already shut down?");
  ImGuiIO& io = ImGui::GetIO();

  ImGui::DestroyPlatformWindows();
  if (auto* vd = viewportData(ImGui::GetMainViewport())) {
    releaseBuffers(vd->buffers);
    IM_DELETE(vd);
    ImGui::GetMainViewport()->RendererUserData = nullptr;
  }
  // The textures only this context uses; a shared font atlas's stay for the others
  for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
    if (texture->RefCount == 1) {
      destroyTexture(texture);
    }
  }
  SDL_ReleaseGPUTransferBuffer(bd->device, bd->textureTransfer);
  for (const Pipeline& pipeline : bd->pipelines) {
    SDL_ReleaseGPUGraphicsPipeline(bd->device, pipeline.pipeline);
  }
  SDL_ReleaseGPUShader(bd->device, bd->vertexShader);
  SDL_ReleaseGPUShader(bd->device, bd->fragmentShader);
  SDL_ReleaseGPUSampler(bd->device, bd->sampler);

  io.BackendRendererName = nullptr;
  io.BackendRendererUserData = nullptr;
  io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasViewports);
  IM_DELETE(bd);
}

void newFrame() {
  const Data* bd = backendData();
  IM_ASSERT(bd != nullptr && "Context or backend not initialized! Did you call ImGuiRenderer::init()?");
  if (bd->sampler == nullptr) {
    createDeviceObjects();
  }
}

void prepareDrawData(ImDrawData* drawData, SDL_GPUCommandBuffer* commandBuffer) {
  // ImGui's texture changes, which are made whether or not there's anything to draw
  if (drawData->Textures != nullptr) {
    for (ImTextureData* texture : *drawData->Textures) {
      if (texture->Status != ImTextureStatus_OK) {
        updateTexture(texture);
      }
    }
  }

  const int width = static_cast<int>(drawData->DisplaySize.x * drawData->FramebufferScale.x);
  const int height = static_cast<int>(drawData->DisplaySize.y * drawData->FramebufferScale.y);
  if (width <= 0 || height <= 0 || drawData->TotalVtxCount <= 0) {
    return;
  }

  const Data* bd = backendData();
  FrameBuffers& buffers = buffersFor(drawData);
  const Uint32 vertexSize = static_cast<Uint32>(drawData->TotalVtxCount) * sizeof(ImDrawVert);
  const Uint32 indexSize = static_cast<Uint32>(drawData->TotalIdxCount) * sizeof(ImDrawIdx);
  if (buffers.vertices == nullptr || buffers.vertexSize < vertexSize) {
    resizeBuffer(buffers.vertices, buffers.vertexTransfer, buffers.vertexSize, vertexSize, SDL_GPU_BUFFERUSAGE_VERTEX);
  }
  if (buffers.indices == nullptr || buffers.indexSize < indexSize) {
    resizeBuffer(buffers.indices, buffers.indexTransfer, buffers.indexSize, indexSize, SDL_GPU_BUFFERUSAGE_INDEX);
  }

  // Cycled: the GPU may still be drawing last frame's from them
  auto* vertices = static_cast<ImDrawVert*>(SDL_MapGPUTransferBuffer(bd->device, buffers.vertexTransfer, true));
  auto* indices = static_cast<ImDrawIdx*>(SDL_MapGPUTransferBuffer(bd->device, buffers.indexTransfer, true));
  for (const ImDrawList* list : drawData->CmdLists) {
    std::memcpy(vertices, list->VtxBuffer.Data, static_cast<size_t>(list->VtxBuffer.Size) * sizeof(ImDrawVert));
    std::memcpy(indices, list->IdxBuffer.Data, static_cast<size_t>(list->IdxBuffer.Size) * sizeof(ImDrawIdx));
    vertices += list->VtxBuffer.Size;
    indices += list->IdxBuffer.Size;
  }
  SDL_UnmapGPUTransferBuffer(bd->device, buffers.vertexTransfer);
  SDL_UnmapGPUTransferBuffer(bd->device, buffers.indexTransfer);

  const SDL_GPUTransferBufferLocation vertexSource{buffers.vertexTransfer, 0};
  const SDL_GPUTransferBufferLocation indexSource{buffers.indexTransfer, 0};
  const SDL_GPUBufferRegion vertexRegion{buffers.vertices, 0, vertexSize};
  const SDL_GPUBufferRegion indexRegion{buffers.indices, 0, indexSize};
  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commandBuffer);
  SDL_UploadToGPUBuffer(copy, &vertexSource, &vertexRegion, true);
  SDL_UploadToGPUBuffer(copy, &indexSource, &indexRegion, true);
  SDL_EndGPUCopyPass(copy);
}

void renderDrawData(ImDrawData* drawData, SDL_GPUCommandBuffer* commandBuffer, SDL_GPURenderPass* renderPass, const SDL_GPUTextureFormat targetFormat) {
  const int width = static_cast<int>(drawData->DisplaySize.x * drawData->FramebufferScale.x);
  const int height = static_cast<int>(drawData->DisplaySize.y * drawData->FramebufferScale.y);
  if (width <= 0 || height <= 0) {
    return;
  }

  Data* bd = backendData();
  const FrameBuffers& buffers = buffersFor(drawData);
  SDL_GPUGraphicsPipeline* pipeline = pipelineFor(targetFormat);

  RenderState state;
  state.device = bd->device;
  state.defaultSampler = state.sampler = bd->sampler;
  ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
  platform.Renderer_RenderState = &state;
  setupRenderState(drawData, state, pipeline, commandBuffer, renderPass, buffers, static_cast<Uint32>(width), static_cast<Uint32>(height));

  // To framebuffer pixels
  const ImVec2 clipOffset = drawData->DisplayPos;
  const ImVec2 clipScale = drawData->FramebufferScale;
  int vertexOffset = 0;
  int indexOffset = 0;
  for (const ImDrawList* list : drawData->CmdLists) {
    for (const ImDrawCmd& command : list->CmdBuffer) {
      if (command.UserCallback != nullptr) {
        if (command.UserCallback == ImDrawCallback_ResetRenderState) {
          setupRenderState(drawData, state, pipeline, commandBuffer, renderPass, buffers, static_cast<Uint32>(width), static_cast<Uint32>(height));
        } else {
          command.UserCallback(list, &command);
        }
        continue;
      }

      // Kept within the target, as SDL_SetGPUScissor() won't take a rectangle outside it
      ImVec2 clipMin((command.ClipRect.x - clipOffset.x) * clipScale.x, (command.ClipRect.y - clipOffset.y) * clipScale.y);
      ImVec2 clipMax((command.ClipRect.z - clipOffset.x) * clipScale.x, (command.ClipRect.w - clipOffset.y) * clipScale.y);
      clipMin = ImMax(clipMin, ImVec2(0.f, 0.f));
      clipMax = ImMin(clipMax, ImVec2(static_cast<float>(width), static_cast<float>(height)));
      if (clipMax.x <= clipMin.x || clipMax.y <= clipMin.y) {
        continue;
      }
      const SDL_Rect scissor{static_cast<int>(clipMin.x), static_cast<int>(clipMin.y), static_cast<int>(clipMax.x - clipMin.x), static_cast<int>(clipMax.y - clipMin.y)};
      SDL_SetGPUScissor(renderPass, &scissor);

      // Textures bring their own sampler, unless a callback chose another. An image whose texture isn't made yet has
      // nothing to draw.
      const auto* binding = reinterpret_cast<const SDL_GPUTextureSamplerBinding*>(static_cast<intptr_t>(command.GetTexID()));
      if (binding == nullptr || binding->texture == nullptr) {
        continue;
      }
      SDL_GPUTextureSamplerBinding textureBinding = *binding;
      if (state.sampler != state.defaultSampler) {
        textureBinding.sampler = state.sampler;
      }
      SDL_BindGPUFragmentSamplers(renderPass, 0, &textureBinding, 1);
      SDL_DrawGPUIndexedPrimitives(renderPass, command.ElemCount, 1, command.IdxOffset + static_cast<Uint32>(indexOffset), static_cast<Sint32>(command.VtxOffset) + vertexOffset, 0);
    }
    indexOffset += list->IdxBuffer.Size;
    vertexOffset += list->VtxBuffer.Size;
  }

  // The whole target again, for anything drawn after ImGui (ImGui #4644)
  const SDL_Rect scissor{0, 0, width, height};
  SDL_SetGPUScissor(renderPass, &scissor);
  platform.Renderer_RenderState = nullptr;
}

} // namespace ImGuiRenderer
