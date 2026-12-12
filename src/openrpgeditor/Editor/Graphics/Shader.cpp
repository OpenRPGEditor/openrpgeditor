#include "Editor/Graphics/Shader.hpp"

#include "Editor/App/Log.hpp"

Shader::Shader(SDL_GPUDevice* device, const std::span<const uint8_t> spirv, const SDL_ShaderCross_ShaderStage stage)
: m_device(device) {
  SDL_ShaderCross_GraphicsShaderMetadata* metadata = SDL_ShaderCross_ReflectGraphicsSPIRV(spirv.data(), spirv.size(), 0);
  if (!metadata) {
    APP_ERROR("Failed to reflect shader: {}", SDL_GetError());
    return;
  }

  SDL_ShaderCross_SPIRV_Info info{};
  info.bytecode = spirv.data();
  info.bytecode_size = spirv.size();
  info.entrypoint = "main";
  info.shader_stage = stage;
  m_shader = SDL_ShaderCross_CompileGraphicsShaderFromSPIRV(m_device, &info, &metadata->resource_info, 0);
  SDL_free(metadata);
  if (!m_shader) {
    APP_ERROR("Failed to compile shader: {}", SDL_GetError());
  }
}

Shader::~Shader() {
  if (m_shader) {
    SDL_ReleaseGPUShader(m_device, m_shader);
  }
}
