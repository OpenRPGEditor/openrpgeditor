# Dear ImGui

In-tree copy of [Dear ImGui](https://github.com/ocornut/imgui) (MIT, see `LICENSE.txt`), taken from the
`docking-layout` branch of [Antidote/imgui](https://github.com/Antidote/imgui) at
`864f506283522bc0359d86e0a3ceac0214e1f02e` (1.92.3 WIP, docking branch plus the stack layout).

Only the parts the editor builds are kept: the core, the stack layout, `misc/cpp`, `misc/freetype`, and the
SDL3 and SDL_GPU backends.

Local changes:

- `backends/imgui_impl_sdlgpu3`: texture IDs are `SDL_GPUTextureSamplerBinding*` (as they were before 1.92.2) instead
  of `SDL_GPUTexture*`, so each texture is sampled with its own sampler. Draws without a texture are skipped, and
  the framebuffer scale follows the swapchain size so a resize mid-frame can't exceed the render target.
- `imgui_stacklayout`: `GetLayoutMinimumSize()`, used by the editor's Qt style layouts.