#pragma once

#include <SDL3/SDL.h>

/**
 * ImGui's platform backend for the editor, on SDL3: input, cursors, clipboard, IME, monitors and the platform windows
 * of ImGui's viewports. Derived from Dear ImGui's imgui_impl_sdl3 (MIT), tailored to the editor.
 *
 * It works on every platform SDL supports. Where the video driver has more than one window (Windows, macOS, X11 and
 * Wayland), ImGui windows can have platform windows of their own, on any monitor:
 *
 *   - Each platform window's DPI scale is its display scale over its pixel density: the monitor's content scale on
 *     Windows and X11, where windows are sized in pixels, and 1 on macOS and Wayland, where the pixel density already
 *     makes up for it. Its framebuffer scale is its pixel density. ImGui scales each window's fonts and style by it.
 *   - Wayland doesn't let windows place themselves, or tell them where they are. Tooltips, menus, combo lists and other
 *     popups are popup windows, placed relative to their parent. Other windows (dialogs, floating docks) are top-level
 *     windows the compositor places and moves: dragging their title bar has the compositor move them, and ImGui keeps
 *     them in a layout of its own, on the monitor the compositor says they're on.
 *
 * Elsewhere (Android, iOS, Emscripten, KMS/DRM and the like) there's the main window only.
 */
namespace ImGuiPlatform {

bool init(SDL_Window* window);
void shutdown();
void newFrame();
// Hands an SDL event to ImGui. Returns true if ImGui used it.
bool processEvent(const SDL_Event& event);

} // namespace ImGuiPlatform
