#pragma once

#include <SDL3/SDL_gpu.h>
#include <SDL3_shadercross/SDL_shadercross.h>

#include <cstdint>
#include <span>

/**
 * A GPU shader created from SPIR-V. SDL_shadercross translates it to whatever the device's driver expects.
 */
class Shader {
public:
  Shader(SDL_GPUDevice* device, std::span<const uint8_t> spirv, SDL_ShaderCross_ShaderStage stage);
  ~Shader();

  Shader(const Shader&) = delete;
  Shader& operator=(const Shader&) = delete;

  [[nodiscard]] SDL_GPUShader* handle() const { return m_shader; }
  explicit operator bool() const { return m_shader != nullptr; }

private:
  SDL_GPUDevice* m_device{nullptr};
  SDL_GPUShader* m_shader{nullptr};
};
