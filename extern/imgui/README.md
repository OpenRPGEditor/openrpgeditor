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
- `imgui_stacklayout`: `GetLayoutMinimumSize()`, used by the editor's Qt style layouts. Ending a layout that was
  started inside `SuspendLayout()` no longer dereferences the suspended (null) layout.
- Docking: `DockBuilderSplitNode()` lays the node's tree out first when the node hasn't been given a size yet, so nodes
  loaded from settings can be split before their dock space is submitted. The editor's `DockLayout` relies on this to
  place new docks in a restored layout.

## Addons

Third party ImGui extensions the editor uses live in `addons/` and are built as part of the `imgui` library, so they
can be changed alongside ImGui itself. Each keeps its license next to its sources.

| Addon | Source | Local changes |
| --- | --- | --- |
| `implot` | [epezent/implot](https://github.com/epezent/implot) at `72de278` | Demo not included. |
| `texteditor` | [goossens/ImGuiColorTextEdit](https://github.com/goossens/ImGuiColorTextEdit) at `a74fb09` | In the `ImGui` namespace so it doesn't clash with the editor's `TextEditor`. TextDiff not included. |
| `knobs` | [altschuler/imgui-knobs](https://github.com/altschuler/imgui-knobs) | |
| `neo_sequencer` | imgui-neo-sequencer by Matěj Vrba (see `LICENSE`) | The wrapping child window takes the size passed to `BeginNeoSequencer()` instead of all remaining space. |
| `notify` | [patrickcjk/imgui-notify](https://github.com/patrickcjk/imgui-notify) | Toast headers use a stack layout to align the dismiss button, toast names are formatted portably, and dismissing no longer reads the toast after removing it. |
