// Derived from Dear ImGui's imgui_impl_sdl3.cpp, (c) 2014-2025 Omar Cornut and contributors, MIT License.
#include "Editor/Graphics/Backends/ImGuiPlatform.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <cstring>
#include <string_view>

namespace ImGuiPlatform {
namespace {

// What the video driver lets the backend do
struct Capabilities {
  // More than one window: ImGui windows can have platform windows of their own
  bool viewports{false};
  // Windows can be placed where ImGui puts them, and say where they are. Not on Wayland.
  bool placeWindows{false};
  // The mouse position and buttons can be read outside the windows, and the mouse captured
  bool globalMouse{false};
  // SDL reports which window the mouse is over reliably, even when it isn't focused. Not on macOS.
  bool hoveredWindow{false};
};

struct Data {
  SDL_Window* window{nullptr};
  SDL_WindowID windowId{0};
  Capabilities can;
  Uint64 time{0};
  char* clipboardText{nullptr};
  char platformName[64]{};
  bool wantUpdateMonitors{true};

  SDL_Window* imeWindow{nullptr};

  SDL_WindowID mouseWindowId{0};
  int mouseButtonsDown{0};
  SDL_Cursor* mouseCursors[ImGuiMouseCursor_COUNT]{};
  SDL_Cursor* mouseLastCursor{nullptr};
  int mousePendingLeaveFrame{0};

  ImVector<SDL_Gamepad*> gamepads;
  bool wantUpdateGamepads{true};
};

// Each viewport's platform window
struct ViewportData {
  SDL_Window* window{nullptr};
  SDL_Window* parent{nullptr};
  SDL_WindowID windowId{0};
  bool owned{false};
  // A popup window, placed relative to its parent
  bool popup{false};
  /**
   * Where ImGui has the window, for windows that can't say where they are: Wayland's top-level windows, and the main
   * window there. The compositor places them; this keeps them in a layout of ImGui's own, on the right monitor, so the
   * mouse's position over them is consistent.
   */
  ImVec2 virtualPos{0.f, 0.f};
  SDL_DisplayID display{0};
};

Data* backendData() { return ImGui::GetCurrentContext() ? static_cast<Data*>(ImGui::GetIO().BackendPlatformUserData) : nullptr; }

ImGuiViewport* viewportForWindowId(const SDL_WindowID id) { return ImGui::FindViewportByPlatformHandle(reinterpret_cast<void*>(static_cast<intptr_t>(id))); }

ViewportData* viewportData(const ImGuiViewport* viewport) { return viewport ? static_cast<ViewportData*>(viewport->PlatformUserData) : nullptr; }

SDL_Window* windowForViewportId(const ImGuiID id) {
  if (id != 0) {
    if (const ImGuiViewport* viewport = ImGui::FindViewportByID(id)) {
      return SDL_GetWindowFromID(static_cast<SDL_WindowID>(reinterpret_cast<intptr_t>(viewport->PlatformHandle)));
    }
  }
  return nullptr;
}

// Where a platform window's top-left is in ImGui's coordinates
ImVec2 windowOrigin(const ViewportData* vd) {
  if (vd == nullptr) {
    return {0.f, 0.f};
  }
  if (vd->popup || !backendData()->can.placeWindows) {
    return vd->virtualPos;
  }
  int x = 0;
  int y = 0;
  SDL_GetWindowPosition(vd->window, &x, &y);
  return {static_cast<float>(x), static_cast<float>(y)};
}

SDL_Rect displayBounds(const SDL_DisplayID display) {
  SDL_Rect rect{0, 0, 0, 0};
  SDL_GetDisplayBounds(display, &rect);
  return rect;
}

// Keeps a Wayland top-level window's place in ImGui's layout on the monitor the compositor says it's on
void followDisplay(ImGuiViewport* viewport, ViewportData* vd) {
  const SDL_DisplayID display = SDL_GetDisplayForWindow(vd->window);
  if (display == 0 || display == vd->display) {
    return;
  }
  const SDL_Rect to = displayBounds(display);
  const SDL_Point at{static_cast<int>(vd->virtualPos.x), static_cast<int>(vd->virtualPos.y)};
  if (!SDL_PointInRect(&at, &to)) {
    // From the monitor ImGui has it on to the same place on the one it's really on
    const SDL_DisplayID from = vd->display != 0 ? vd->display : SDL_GetDisplayForPoint(&at);
    if (from != 0) {
      const SDL_Rect fromBounds = displayBounds(from);
      vd->virtualPos += ImVec2{static_cast<float>(to.x - fromBounds.x), static_cast<float>(to.y - fromBounds.y)};
    } else {
      vd->virtualPos = {static_cast<float>(to.x), static_cast<float>(to.y)};
    }
    vd->virtualPos.x = ImClamp(vd->virtualPos.x, static_cast<float>(to.x), static_cast<float>(to.x + ImMax(0, to.w - 1)));
    vd->virtualPos.y = ImClamp(vd->virtualPos.y, static_cast<float>(to.y), static_cast<float>(to.y + ImMax(0, to.h - 1)));
    viewport->PlatformRequestMove = true;
  }
  vd->display = display;
}

const char* getClipboardText(ImGuiContext*) {
  Data* bd = backendData();
  if (bd->clipboardText) {
    SDL_free(bd->clipboardText);
  }
  bd->clipboardText = SDL_GetClipboardText();
  return bd->clipboardText;
}

void setClipboardText(ImGuiContext*, const char* text) { SDL_SetClipboardText(text); }

void setImeData(ImGuiContext*, ImGuiViewport* viewport, ImGuiPlatformImeData* data) {
  Data* bd = backendData();
  SDL_Window* window = SDL_GetWindowFromID(static_cast<SDL_WindowID>(reinterpret_cast<intptr_t>(viewport->PlatformHandle)));
  if ((!(data->WantVisible || data->WantTextInput) || bd->imeWindow != window) && bd->imeWindow != nullptr) {
    SDL_StopTextInput(bd->imeWindow);
    bd->imeWindow = nullptr;
  }
  if (data->WantVisible) {
    const SDL_Rect rect{static_cast<int>(data->InputPos.x - viewport->Pos.x), static_cast<int>(data->InputPos.y - viewport->Pos.y + data->InputLineHeight), 1, static_cast<int>(data->InputLineHeight)};
    SDL_SetTextInputArea(window, &rect, 0);
    bd->imeWindow = window;
  }
  if (!SDL_TextInputActive(window) && (data->WantVisible || data->WantTextInput)) {
    SDL_StartTextInput(window);
  }
}

ImGuiKey keyEventToImGuiKey(SDL_Keycode keycode, SDL_Scancode scancode) {
  // Keypad doesn't have individual key values in SDL3
  switch (scancode) {
  case SDL_SCANCODE_KP_0:
    return ImGuiKey_Keypad0;
  case SDL_SCANCODE_KP_1:
    return ImGuiKey_Keypad1;
  case SDL_SCANCODE_KP_2:
    return ImGuiKey_Keypad2;
  case SDL_SCANCODE_KP_3:
    return ImGuiKey_Keypad3;
  case SDL_SCANCODE_KP_4:
    return ImGuiKey_Keypad4;
  case SDL_SCANCODE_KP_5:
    return ImGuiKey_Keypad5;
  case SDL_SCANCODE_KP_6:
    return ImGuiKey_Keypad6;
  case SDL_SCANCODE_KP_7:
    return ImGuiKey_Keypad7;
  case SDL_SCANCODE_KP_8:
    return ImGuiKey_Keypad8;
  case SDL_SCANCODE_KP_9:
    return ImGuiKey_Keypad9;
  case SDL_SCANCODE_KP_PERIOD:
    return ImGuiKey_KeypadDecimal;
  case SDL_SCANCODE_KP_DIVIDE:
    return ImGuiKey_KeypadDivide;
  case SDL_SCANCODE_KP_MULTIPLY:
    return ImGuiKey_KeypadMultiply;
  case SDL_SCANCODE_KP_MINUS:
    return ImGuiKey_KeypadSubtract;
  case SDL_SCANCODE_KP_PLUS:
    return ImGuiKey_KeypadAdd;
  case SDL_SCANCODE_KP_ENTER:
    return ImGuiKey_KeypadEnter;
  case SDL_SCANCODE_KP_EQUALS:
    return ImGuiKey_KeypadEqual;
  default:
    break;
  }
  switch (keycode) {
  case SDLK_TAB:
    return ImGuiKey_Tab;
  case SDLK_LEFT:
    return ImGuiKey_LeftArrow;
  case SDLK_RIGHT:
    return ImGuiKey_RightArrow;
  case SDLK_UP:
    return ImGuiKey_UpArrow;
  case SDLK_DOWN:
    return ImGuiKey_DownArrow;
  case SDLK_PAGEUP:
    return ImGuiKey_PageUp;
  case SDLK_PAGEDOWN:
    return ImGuiKey_PageDown;
  case SDLK_HOME:
    return ImGuiKey_Home;
  case SDLK_END:
    return ImGuiKey_End;
  case SDLK_INSERT:
    return ImGuiKey_Insert;
  case SDLK_DELETE:
    return ImGuiKey_Delete;
  case SDLK_BACKSPACE:
    return ImGuiKey_Backspace;
  case SDLK_SPACE:
    return ImGuiKey_Space;
  case SDLK_RETURN:
    return ImGuiKey_Enter;
  case SDLK_ESCAPE:
    return ImGuiKey_Escape;
  // case SDLK_APOSTROPHE: return ImGuiKey_Apostrophe;
  case SDLK_COMMA:
    return ImGuiKey_Comma;
  // case SDLK_MINUS: return ImGuiKey_Minus;
  case SDLK_PERIOD:
    return ImGuiKey_Period;
  // case SDLK_SLASH: return ImGuiKey_Slash;
  case SDLK_SEMICOLON:
    return ImGuiKey_Semicolon;
  // case SDLK_EQUALS: return ImGuiKey_Equal;
  // case SDLK_LEFTBRACKET: return ImGuiKey_LeftBracket;
  // case SDLK_BACKSLASH: return ImGuiKey_Backslash;
  // case SDLK_RIGHTBRACKET: return ImGuiKey_RightBracket;
  // case SDLK_GRAVE: return ImGuiKey_GraveAccent;
  case SDLK_CAPSLOCK:
    return ImGuiKey_CapsLock;
  case SDLK_SCROLLLOCK:
    return ImGuiKey_ScrollLock;
  case SDLK_NUMLOCKCLEAR:
    return ImGuiKey_NumLock;
  case SDLK_PRINTSCREEN:
    return ImGuiKey_PrintScreen;
  case SDLK_PAUSE:
    return ImGuiKey_Pause;
  case SDLK_LCTRL:
    return ImGuiKey_LeftCtrl;
  case SDLK_LSHIFT:
    return ImGuiKey_LeftShift;
  case SDLK_LALT:
    return ImGuiKey_LeftAlt;
  case SDLK_LGUI:
    return ImGuiKey_LeftSuper;
  case SDLK_RCTRL:
    return ImGuiKey_RightCtrl;
  case SDLK_RSHIFT:
    return ImGuiKey_RightShift;
  case SDLK_RALT:
    return ImGuiKey_RightAlt;
  case SDLK_RGUI:
    return ImGuiKey_RightSuper;
  case SDLK_APPLICATION:
    return ImGuiKey_Menu;
  case SDLK_0:
    return ImGuiKey_0;
  case SDLK_1:
    return ImGuiKey_1;
  case SDLK_2:
    return ImGuiKey_2;
  case SDLK_3:
    return ImGuiKey_3;
  case SDLK_4:
    return ImGuiKey_4;
  case SDLK_5:
    return ImGuiKey_5;
  case SDLK_6:
    return ImGuiKey_6;
  case SDLK_7:
    return ImGuiKey_7;
  case SDLK_8:
    return ImGuiKey_8;
  case SDLK_9:
    return ImGuiKey_9;
  case SDLK_A:
    return ImGuiKey_A;
  case SDLK_B:
    return ImGuiKey_B;
  case SDLK_C:
    return ImGuiKey_C;
  case SDLK_D:
    return ImGuiKey_D;
  case SDLK_E:
    return ImGuiKey_E;
  case SDLK_F:
    return ImGuiKey_F;
  case SDLK_G:
    return ImGuiKey_G;
  case SDLK_H:
    return ImGuiKey_H;
  case SDLK_I:
    return ImGuiKey_I;
  case SDLK_J:
    return ImGuiKey_J;
  case SDLK_K:
    return ImGuiKey_K;
  case SDLK_L:
    return ImGuiKey_L;
  case SDLK_M:
    return ImGuiKey_M;
  case SDLK_N:
    return ImGuiKey_N;
  case SDLK_O:
    return ImGuiKey_O;
  case SDLK_P:
    return ImGuiKey_P;
  case SDLK_Q:
    return ImGuiKey_Q;
  case SDLK_R:
    return ImGuiKey_R;
  case SDLK_S:
    return ImGuiKey_S;
  case SDLK_T:
    return ImGuiKey_T;
  case SDLK_U:
    return ImGuiKey_U;
  case SDLK_V:
    return ImGuiKey_V;
  case SDLK_W:
    return ImGuiKey_W;
  case SDLK_X:
    return ImGuiKey_X;
  case SDLK_Y:
    return ImGuiKey_Y;
  case SDLK_Z:
    return ImGuiKey_Z;
  case SDLK_F1:
    return ImGuiKey_F1;
  case SDLK_F2:
    return ImGuiKey_F2;
  case SDLK_F3:
    return ImGuiKey_F3;
  case SDLK_F4:
    return ImGuiKey_F4;
  case SDLK_F5:
    return ImGuiKey_F5;
  case SDLK_F6:
    return ImGuiKey_F6;
  case SDLK_F7:
    return ImGuiKey_F7;
  case SDLK_F8:
    return ImGuiKey_F8;
  case SDLK_F9:
    return ImGuiKey_F9;
  case SDLK_F10:
    return ImGuiKey_F10;
  case SDLK_F11:
    return ImGuiKey_F11;
  case SDLK_F12:
    return ImGuiKey_F12;
  case SDLK_F13:
    return ImGuiKey_F13;
  case SDLK_F14:
    return ImGuiKey_F14;
  case SDLK_F15:
    return ImGuiKey_F15;
  case SDLK_F16:
    return ImGuiKey_F16;
  case SDLK_F17:
    return ImGuiKey_F17;
  case SDLK_F18:
    return ImGuiKey_F18;
  case SDLK_F19:
    return ImGuiKey_F19;
  case SDLK_F20:
    return ImGuiKey_F20;
  case SDLK_F21:
    return ImGuiKey_F21;
  case SDLK_F22:
    return ImGuiKey_F22;
  case SDLK_F23:
    return ImGuiKey_F23;
  case SDLK_F24:
    return ImGuiKey_F24;
  case SDLK_AC_BACK:
    return ImGuiKey_AppBack;
  case SDLK_AC_FORWARD:
    return ImGuiKey_AppForward;
  default:
    break;
  }

  // Fallback to scancode
  switch (scancode) {
  case SDL_SCANCODE_GRAVE:
    return ImGuiKey_GraveAccent;
  case SDL_SCANCODE_MINUS:
    return ImGuiKey_Minus;
  case SDL_SCANCODE_EQUALS:
    return ImGuiKey_Equal;
  case SDL_SCANCODE_LEFTBRACKET:
    return ImGuiKey_LeftBracket;
  case SDL_SCANCODE_RIGHTBRACKET:
    return ImGuiKey_RightBracket;
  case SDL_SCANCODE_NONUSBACKSLASH:
    return ImGuiKey_Oem102;
  case SDL_SCANCODE_BACKSLASH:
    return ImGuiKey_Backslash;
  case SDL_SCANCODE_SEMICOLON:
    return ImGuiKey_Semicolon;
  case SDL_SCANCODE_APOSTROPHE:
    return ImGuiKey_Apostrophe;
  case SDL_SCANCODE_COMMA:
    return ImGuiKey_Comma;
  case SDL_SCANCODE_PERIOD:
    return ImGuiKey_Period;
  case SDL_SCANCODE_SLASH:
    return ImGuiKey_Slash;
  default:
    break;
  }
  return ImGuiKey_None;
}

void updateKeyModifiers(const SDL_Keymod mods) {
  ImGuiIO& io = ImGui::GetIO();
  io.AddKeyEvent(ImGuiMod_Ctrl, (mods & SDL_KMOD_CTRL) != 0);
  io.AddKeyEvent(ImGuiMod_Shift, (mods & SDL_KMOD_SHIFT) != 0);
  io.AddKeyEvent(ImGuiMod_Alt, (mods & SDL_KMOD_ALT) != 0);
  io.AddKeyEvent(ImGuiMod_Super, (mods & SDL_KMOD_GUI) != 0);
}

void updateMonitors() {
  Data* bd = backendData();
  ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
  platform.Monitors.resize(0);
  bd->wantUpdateMonitors = false;

  int count = 0;
  SDL_DisplayID* displays = SDL_GetDisplays(&count);
  for (int n = 0; n < count; n++) {
    const SDL_DisplayID display = displays[n];
    ImGuiPlatformMonitor monitor;
    SDL_Rect rect = displayBounds(display);
    monitor.MainPos = monitor.WorkPos = ImVec2(static_cast<float>(rect.x), static_cast<float>(rect.y));
    monitor.MainSize = monitor.WorkSize = ImVec2(static_cast<float>(rect.w), static_cast<float>(rect.h));
    if (SDL_GetDisplayUsableBounds(display, &rect) && rect.w > 0 && rect.h > 0) {
      monitor.WorkPos = ImVec2(static_cast<float>(rect.x), static_cast<float>(rect.y));
      monitor.WorkSize = ImVec2(static_cast<float>(rect.w), static_cast<float>(rect.h));
    }
    // The scale for content on this monitor: its content scale over the pixel density windows on it have, which is 1
    // on Windows and X11, and makes up for it on macOS and Wayland
    float density = 1.f;
    if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display); mode && mode->pixel_density > 0.f) {
      density = mode->pixel_density;
    }
    monitor.DpiScale = SDL_GetDisplayContentScale(display) / density;
    monitor.PlatformHandle = reinterpret_cast<void*>(static_cast<intptr_t>(display));
    if (monitor.DpiScale <= 0.f) {
      continue; // Virtual monitors of some accessibility tools have no DPI, see ImGui #7902
    }
    platform.Monitors.push_back(monitor);
  }
  SDL_free(displays);
}

void windowSizeAndFramebufferScale(SDL_Window* window, ImVec2* size, ImVec2* framebufferScale) {
  int w = 0;
  int h = 0;
  SDL_GetWindowSize(window, &w, &h);
  if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
    w = h = 0;
  }
  if (size) {
    *size = ImVec2(static_cast<float>(w), static_cast<float>(h));
  }
  if (framebufferScale) {
    const float density = SDL_GetWindowPixelDensity(window);
    *framebufferScale = density > 0.f ? ImVec2(density, density) : ImVec2(1.f, 1.f);
  }
}

// The scale for content in a window: its display scale over its pixel density, see the header
float windowDpiScale(SDL_Window* window) {
  const float density = SDL_GetWindowPixelDensity(window);
  const float scale = SDL_GetWindowDisplayScale(window);
  return density > 0.f && scale > 0.f ? scale / density : 1.f;
}

void updateMouseData() {
  Data* bd = backendData();
  ImGuiIO& io = ImGui::GetIO();

  // Captured while dragging, so drags can go outside the windows
  if (bd->can.globalMouse) {
    bool wantCapture = false;
    for (int button = 0; button < ImGuiMouseButton_COUNT && !wantCapture; button++) {
      wantCapture = ImGui::IsMouseDragging(button, 1.f);
    }
    SDL_CaptureMouse(wantCapture);
  }

  SDL_Window* focused = SDL_GetKeyboardFocus();
  const bool appFocused = focused && (bd->window == focused || viewportForWindowId(SDL_GetWindowID(focused)) != nullptr);
  if (appFocused) {
    // ImGui moving the mouse, rarely, as with io.ConfigNavMoveSetMousePos
    if (io.WantSetMousePos) {
      if (bd->can.globalMouse && (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)) {
        SDL_WarpMouseGlobal(io.MousePos.x, io.MousePos.y);
      } else if (ImGuiViewport* viewport = viewportForWindowId(SDL_GetWindowID(focused))) {
        const ImVec2 origin = (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) ? windowOrigin(viewportData(viewport)) : ImVec2{0.f, 0.f};
        SDL_WarpMouseInWindow(focused, io.MousePos.x - origin.x, io.MousePos.y - origin.y);
      }
    }

    // The mouse's position when it's outside the windows but the app has focus, where it can be read
    if (bd->can.globalMouse && bd->mouseButtonsDown == 0 && !SDL_GetWindowRelativeMouseMode(bd->window)) {
      float x = 0.f;
      float y = 0.f;
      SDL_GetGlobalMouseState(&x, &y);
      if (!(io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)) {
        int windowX = 0;
        int windowY = 0;
        SDL_GetWindowPosition(focused, &windowX, &windowY);
        x -= static_cast<float>(windowX);
        y -= static_cast<float>(windowY);
      }
      io.AddMousePosEvent(x, y);
    }
  }

  // The viewport under the mouse, as SDL tells it
  if (io.BackendFlags & ImGuiBackendFlags_HasMouseHoveredViewport) {
    ImGuiID id = 0;
    if (const ImGuiViewport* viewport = viewportForWindowId(bd->mouseWindowId)) {
      id = viewport->ID;
    }
    io.AddMouseViewportEvent(id);
  }
}

void updateMouseCursor() {
  ImGuiIO& io = ImGui::GetIO();
  if (io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange) {
    return;
  }
  Data* bd = backendData();
  const ImGuiMouseCursor cursor = ImGui::GetMouseCursor();
  if (io.MouseDrawCursor || cursor == ImGuiMouseCursor_None) {
    SDL_HideCursor();
    return;
  }
  SDL_Cursor* expected = bd->mouseCursors[cursor] ? bd->mouseCursors[cursor] : bd->mouseCursors[ImGuiMouseCursor_Arrow];
  if (bd->mouseLastCursor != expected) {
    SDL_SetCursor(expected);
    bd->mouseLastCursor = expected;
  }
  SDL_ShowCursor();
}

void closeGamepads() {
  Data* bd = backendData();
  for (SDL_Gamepad* gamepad : bd->gamepads) {
    SDL_CloseGamepad(gamepad);
  }
  bd->gamepads.resize(0);
}

void updateGamepadButton(Data* bd, ImGuiIO& io, const ImGuiKey key, const SDL_GamepadButton button) {
  bool down = false;
  for (SDL_Gamepad* gamepad : bd->gamepads) {
    down |= SDL_GetGamepadButton(gamepad, button);
  }
  io.AddKeyEvent(key, down);
}

void updateGamepadAnalog(Data* bd, ImGuiIO& io, const ImGuiKey key, const SDL_GamepadAxis axis, const float v0, const float v1) {
  float value = 0.f;
  for (SDL_Gamepad* gamepad : bd->gamepads) {
    value = ImMax(value, ImSaturate((static_cast<float>(SDL_GetGamepadAxis(gamepad, axis)) - v0) / (v1 - v0)));
  }
  io.AddKeyAnalogEvent(key, value > 0.1f, value);
}

void updateGamepads() {
  ImGuiIO& io = ImGui::GetIO();
  Data* bd = backendData();
  // The first gamepad, as the editor only needs one
  if (bd->wantUpdateGamepads) {
    closeGamepads();
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    for (int n = 0; n < count; n++) {
      if (SDL_Gamepad* gamepad = SDL_OpenGamepad(ids[n])) {
        bd->gamepads.push_back(gamepad);
        break;
      }
    }
    bd->wantUpdateGamepads = false;
    SDL_free(ids);
  }

  io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
  if (bd->gamepads.Size == 0) {
    return;
  }
  io.BackendFlags |= ImGuiBackendFlags_HasGamepad;

  constexpr int ThumbDeadZone = 8000; // As SDL_gamepad.h suggests
  updateGamepadButton(bd, io, ImGuiKey_GamepadStart, SDL_GAMEPAD_BUTTON_START);
  updateGamepadButton(bd, io, ImGuiKey_GamepadBack, SDL_GAMEPAD_BUTTON_BACK);
  updateGamepadButton(bd, io, ImGuiKey_GamepadFaceLeft, SDL_GAMEPAD_BUTTON_WEST);
  updateGamepadButton(bd, io, ImGuiKey_GamepadFaceRight, SDL_GAMEPAD_BUTTON_EAST);
  updateGamepadButton(bd, io, ImGuiKey_GamepadFaceUp, SDL_GAMEPAD_BUTTON_NORTH);
  updateGamepadButton(bd, io, ImGuiKey_GamepadFaceDown, SDL_GAMEPAD_BUTTON_SOUTH);
  updateGamepadButton(bd, io, ImGuiKey_GamepadDpadLeft, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
  updateGamepadButton(bd, io, ImGuiKey_GamepadDpadRight, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
  updateGamepadButton(bd, io, ImGuiKey_GamepadDpadUp, SDL_GAMEPAD_BUTTON_DPAD_UP);
  updateGamepadButton(bd, io, ImGuiKey_GamepadDpadDown, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
  updateGamepadButton(bd, io, ImGuiKey_GamepadL1, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
  updateGamepadButton(bd, io, ImGuiKey_GamepadR1, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadL2, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0.f, 32767.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadR2, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.f, 32767.f);
  updateGamepadButton(bd, io, ImGuiKey_GamepadL3, SDL_GAMEPAD_BUTTON_LEFT_STICK);
  updateGamepadButton(bd, io, ImGuiKey_GamepadR3, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadLStickLeft, SDL_GAMEPAD_AXIS_LEFTX, -ThumbDeadZone, -32768.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadLStickRight, SDL_GAMEPAD_AXIS_LEFTX, +ThumbDeadZone, +32767.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadLStickUp, SDL_GAMEPAD_AXIS_LEFTY, -ThumbDeadZone, -32768.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadLStickDown, SDL_GAMEPAD_AXIS_LEFTY, +ThumbDeadZone, +32767.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadRStickLeft, SDL_GAMEPAD_AXIS_RIGHTX, -ThumbDeadZone, -32768.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadRStickRight, SDL_GAMEPAD_AXIS_RIGHTX, +ThumbDeadZone, +32767.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadRStickUp, SDL_GAMEPAD_AXIS_RIGHTY, -ThumbDeadZone, -32768.f);
  updateGamepadAnalog(bd, io, ImGuiKey_GamepadRStickDown, SDL_GAMEPAD_AXIS_RIGHTY, +ThumbDeadZone, +32767.f);
}

void setupPlatformHandles(ImGuiViewport* viewport, SDL_Window* window) {
  viewport->PlatformHandle = reinterpret_cast<void*>(static_cast<intptr_t>(SDL_GetWindowID(window)));
  viewport->PlatformHandleRaw = nullptr;
#if defined(_WIN32) && !defined(__WINRT__)
  viewport->PlatformHandleRaw = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__APPLE__)
  viewport->PlatformHandleRaw = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#endif
}

//-----------------------------------------------------------------------------
// Platform windows for ImGui's viewports
//-----------------------------------------------------------------------------

// The ImGui window a viewport is for
ImGuiWindow* viewportWindow(ImGuiViewport* viewport) { return static_cast<ImGuiViewportP*>(viewport)->Window; }

/**
 * On Wayland, where the compositor moves top-level windows: a press on the title bar of the ImGui window in it, or the
 * empty part of a dock's tab bar, has the compositor move it, and a press on its edges has it resize it. Anything ImGui
 * would take the press for (the close button, a tab) isn't the title bar's.
 */
SDL_HitTestResult hitTest(SDL_Window* window, const SDL_Point* area, void*) {
  if (ImGui::GetCurrentContext() == nullptr) {
    return SDL_HITTEST_NORMAL;
  }
  ImGuiViewport* viewport = viewportForWindowId(SDL_GetWindowID(window));
  ImGuiWindow* imguiWindow = viewport ? viewportWindow(viewport) : nullptr;
  if (imguiWindow == nullptr || (imguiWindow->Flags & ImGuiWindowFlags_NoMove)) {
    return SDL_HITTEST_NORMAL;
  }
  const ImGuiContext& g = *ImGui::GetCurrentContext();
  // Its edges resize it, as ImGui can't move its left and top edges
  if (!(imguiWindow->Flags & ImGuiWindowFlags_NoResize) && !(imguiWindow->Flags & ImGuiWindowFlags_AlwaysAutoResize)) {
    int w = 0;
    int h = 0;
    SDL_GetWindowSize(window, &w, &h);
    const int edge = ImMax(2, static_cast<int>(g.WindowsBorderHoverPadding + 0.5f));
    const bool left = area->x < edge;
    const bool right = area->x >= w - edge;
    const bool top = area->y < edge;
    const bool bottom = area->y >= h - edge;
    if (top && left) {
      return SDL_HITTEST_RESIZE_TOPLEFT;
    }
    if (top && right) {
      return SDL_HITTEST_RESIZE_TOPRIGHT;
    }
    if (bottom && left) {
      return SDL_HITTEST_RESIZE_BOTTOMLEFT;
    }
    if (bottom && right) {
      return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
    }
    if (left) {
      return SDL_HITTEST_RESIZE_LEFT;
    }
    if (right) {
      return SDL_HITTEST_RESIZE_RIGHT;
    }
    if (top) {
      return SDL_HITTEST_RESIZE_TOP;
    }
    if (bottom) {
      return SDL_HITTEST_RESIZE_BOTTOM;
    }
  }
  if (g.HoveredId != 0) {
    return SDL_HITTEST_NORMAL;
  }
  const ImVec2 point = viewport->Pos + ImVec2{static_cast<float>(area->x), static_cast<float>(area->y)};
  ImRect bar = imguiWindow->TitleBarRect();
  if (imguiWindow->Flags & ImGuiWindowFlags_NoTitleBar) {
    const ImGuiDockNode* node = imguiWindow->DockNodeAsHost;
    if (node == nullptr || node->TabBar == nullptr) {
      return SDL_HITTEST_NORMAL;
    }
    bar = node->TabBar->BarRect;
  }
  return bar.Contains(point) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}

void createWindow(ImGuiViewport* viewport) {
  Data* bd = backendData();
  auto* vd = IM_NEW(ViewportData)();
  viewport->PlatformUserData = vd;
  vd->parent = windowForViewportId(viewport->ParentViewportId);
  if (vd->parent == nullptr) {
    vd->parent = bd->window;
  }

  SDL_WindowFlags flags = SDL_WINDOW_HIDDEN;
  flags |= SDL_GetWindowFlags(bd->window) & SDL_WINDOW_HIGH_PIXEL_DENSITY;
  // Resizable even without decorations: SDL otherwise gives the window a fixed size, which on Wayland has the
  // compositor refuse to resize it from its edges, and ImGui can't either, as the edges are the compositor's
  flags |= SDL_WINDOW_RESIZABLE;
  flags |= (viewport->Flags & ImGuiViewportFlags_NoDecoration) ? SDL_WINDOW_BORDERLESS : 0;

  const ImGuiWindow* imguiWindow = viewportWindow(viewport);
  const bool tooltip = imguiWindow && (imguiWindow->Flags & ImGuiWindowFlags_Tooltip);
  const bool popup = imguiWindow && (imguiWindow->Flags & ImGuiWindowFlags_Popup) && !(imguiWindow->Flags & ImGuiWindowFlags_Modal);
  if (!bd->can.placeWindows && (tooltip || popup)) {
    // Wayland: placed relative to the parent, exactly where ImGui puts it
    vd->popup = true;
    const ImGuiViewport* parentViewport = viewportForWindowId(SDL_GetWindowID(vd->parent));
    const ImVec2 parentOrigin = parentViewport ? parentViewport->Pos : ImVec2{0.f, 0.f};
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, vd->parent);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, static_cast<Sint64>(viewport->Pos.x - parentOrigin.x));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, static_cast<Sint64>(viewport->Pos.y - parentOrigin.y));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, static_cast<Sint64>(ImMax(1.f, viewport->Size.x)));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, static_cast<Sint64>(ImMax(1.f, viewport->Size.y)));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, static_cast<Sint64>((flags & ~SDL_WINDOW_RESIZABLE) | (tooltip ? SDL_WINDOW_TOOLTIP : SDL_WINDOW_POPUP_MENU)));
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_CONSTRAIN_POPUP_BOOLEAN, false);
    vd->window = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    vd->virtualPos = viewport->Pos;
  } else {
    flags |= (viewport->Flags & ImGuiViewportFlags_NoTaskBarIcon) ? SDL_WINDOW_UTILITY : 0;
    flags |= (viewport->Flags & ImGuiViewportFlags_TopMost) ? SDL_WINDOW_ALWAYS_ON_TOP : 0;
    vd->window = SDL_CreateWindow("No Title Yet", static_cast<int>(viewport->Size.x), static_cast<int>(viewport->Size.y), flags);
#ifndef __APPLE__ // On macOS, parented windows can't go to another monitor
    SDL_SetWindowParent(vd->window, vd->parent);
#endif
    if (bd->can.placeWindows) {
      SDL_SetWindowPosition(vd->window, static_cast<int>(viewport->Pos.x), static_cast<int>(viewport->Pos.y));
    } else {
      // Wayland: the compositor places and moves it, ImGui keeps it where it was put in its own layout
      vd->virtualPos = viewport->Pos;
      viewport->PlatformMovesWindow = true;
      SDL_SetWindowHitTest(vd->window, hitTest, nullptr);
    }
  }
  vd->owned = true;
  vd->windowId = SDL_GetWindowID(vd->window);
  setupPlatformHandles(viewport, vd->window);
}

void destroyWindow(ImGuiViewport* viewport) {
  if (auto* vd = viewportData(viewport)) {
    if (vd->window && vd->owned) {
      SDL_DestroyWindow(vd->window);
    }
    vd->window = nullptr;
    IM_DELETE(vd);
  }
  viewport->PlatformUserData = viewport->PlatformHandle = nullptr;
  viewport->PlatformMovesWindow = false;
}

void showWindow(ImGuiViewport* viewport) {
  const auto* vd = viewportData(viewport);
#if defined(_WIN32) && !(defined(WINAPI_FAMILY) && ((defined(WINAPI_FAMILY_APP) && WINAPI_FAMILY == WINAPI_FAMILY_APP) || (defined(WINAPI_FAMILY_GAMES) && WINAPI_FAMILY == WINAPI_FAMILY_GAMES)))
  // SDL_WINDOW_UTILITY doesn't affect child windows on Windows, the task bar icon is shown this way instead (ImGui #7989)
  if (!(viewport->Flags & ImGuiViewportFlags_NoTaskBarIcon)) {
    HWND hwnd = static_cast<HWND>(viewport->PlatformHandleRaw);
    LONG exStyle = ::GetWindowLong(hwnd, GWL_EXSTYLE);
    exStyle |= WS_EX_APPWINDOW;
    exStyle &= ~WS_EX_TOOLWINDOW;
    ::ShowWindow(hwnd, SW_HIDE);
    ::SetWindowLong(hwnd, GWL_EXSTYLE, exStyle);
  }
#endif
#ifdef __APPLE__
  SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "1"); // Otherwise they appear behind
#else
  SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, (viewport->Flags & ImGuiViewportFlags_NoFocusOnAppearing) ? "0" : "1");
#endif
  SDL_ShowWindow(vd->window);
}

void updateWindow(ImGuiViewport* viewport) {
  auto* vd = viewportData(viewport);
  Data* bd = backendData();
#ifndef __APPLE__
  // A parent that changed after the window was made
  if (!vd->popup) {
    SDL_Window* parent = windowForViewportId(viewport->ParentViewportId);
    if (parent == nullptr) {
      parent = bd->window;
    }
    if (parent != vd->parent) {
      vd->parent = parent;
      SDL_SetWindowParent(vd->window, vd->parent);
    }
  }
#endif
  if (!bd->can.placeWindows && !vd->popup) {
    followDisplay(viewport, vd);
  }
}

ImVec2 getWindowPos(ImGuiViewport* viewport) { return windowOrigin(viewportData(viewport)); }

void setWindowPos(ImGuiViewport* viewport, const ImVec2 pos) {
  auto* vd = viewportData(viewport);
  if (vd->popup) {
    // Relative to the parent
    const ImGuiViewport* parentViewport = viewportForWindowId(SDL_GetWindowID(vd->parent));
    const ImVec2 parentOrigin = parentViewport ? parentViewport->Pos : ImVec2{0.f, 0.f};
    SDL_SetWindowPosition(vd->window, static_cast<int>(pos.x - parentOrigin.x), static_cast<int>(pos.y - parentOrigin.y));
    vd->virtualPos = pos;
  } else if (backendData()->can.placeWindows) {
    SDL_SetWindowPosition(vd->window, static_cast<int>(pos.x), static_cast<int>(pos.y));
  } else {
    vd->virtualPos = pos;
  }
}

ImVec2 getWindowSize(ImGuiViewport* viewport) {
  int w = 0;
  int h = 0;
  SDL_GetWindowSize(viewportData(viewport)->window, &w, &h);
  return {static_cast<float>(w), static_cast<float>(h)};
}

void setWindowSize(ImGuiViewport* viewport, const ImVec2 size) { SDL_SetWindowSize(viewportData(viewport)->window, static_cast<int>(size.x), static_cast<int>(size.y)); }

ImVec2 getWindowFramebufferScale(ImGuiViewport* viewport) {
  ImVec2 scale;
  windowSizeAndFramebufferScale(viewportData(viewport)->window, nullptr, &scale);
  return scale;
}

float getWindowDpiScale(ImGuiViewport* viewport) { return windowDpiScale(viewportData(viewport)->window); }

void setWindowTitle(ImGuiViewport* viewport, const char* title) { SDL_SetWindowTitle(viewportData(viewport)->window, title); }

void setWindowAlpha(ImGuiViewport* viewport, const float alpha) { SDL_SetWindowOpacity(viewportData(viewport)->window, alpha); }

void setWindowFocus(ImGuiViewport* viewport) { SDL_RaiseWindow(viewportData(viewport)->window); }

bool getWindowFocus(ImGuiViewport* viewport) { return (SDL_GetWindowFlags(viewportData(viewport)->window) & SDL_WINDOW_INPUT_FOCUS) != 0; }

bool getWindowMinimized(ImGuiViewport* viewport) { return (SDL_GetWindowFlags(viewportData(viewport)->window) & SDL_WINDOW_MINIMIZED) != 0; }

void initViewports() {
  ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
  platform.Platform_CreateWindow = createWindow;
  platform.Platform_DestroyWindow = destroyWindow;
  platform.Platform_ShowWindow = showWindow;
  platform.Platform_UpdateWindow = updateWindow;
  platform.Platform_SetWindowPos = setWindowPos;
  platform.Platform_GetWindowPos = getWindowPos;
  platform.Platform_SetWindowSize = setWindowSize;
  platform.Platform_GetWindowSize = getWindowSize;
  platform.Platform_GetWindowFramebufferScale = getWindowFramebufferScale;
  platform.Platform_GetWindowDpiScale = getWindowDpiScale;
  platform.Platform_SetWindowFocus = setWindowFocus;
  platform.Platform_GetWindowFocus = getWindowFocus;
  platform.Platform_GetWindowMinimized = getWindowMinimized;
  platform.Platform_SetWindowTitle = setWindowTitle;
  platform.Platform_SetWindowAlpha = setWindowAlpha;
}

} // namespace

bool init(SDL_Window* window) {
  ImGuiIO& io = ImGui::GetIO();
  IMGUI_CHECKVERSION();
  IM_ASSERT(io.BackendPlatformUserData == nullptr && "Already initialized a platform backend!");

  auto* bd = IM_NEW(Data)();
  const int linked = SDL_GetVersion();
  const char* driver = SDL_GetCurrentVideoDriver();
  snprintf(bd->platformName, sizeof(bd->platformName), "OpenRPGEditor SDL3 %d.%d.%d (%s)", SDL_VERSIONNUM_MAJOR(linked), SDL_VERSIONNUM_MINOR(linked), SDL_VERSIONNUM_MICRO(linked),
           driver ? driver : "?");
  io.BackendPlatformUserData = bd;
  io.BackendPlatformName = bd->platformName;
  io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors | ImGuiBackendFlags_HasSetMousePos;

  bd->window = window;
  bd->windowId = SDL_GetWindowID(window);

  // What the video driver can do. Drivers with a single window, as on phones, consoles and the web, get none of it.
  // Offscreen, for running without a display, has windows that, as on Wayland, can't be placed.
  const std::string_view name = driver ? driver : "";
  const bool placedByOthers = name == "wayland" || name == "offscreen";
  const bool placedByUs = name == "windows" || name == "cocoa" || name == "x11";
  bd->can.viewports = placedByUs || placedByOthers;
  bd->can.placeWindows = placedByUs;
  bd->can.globalMouse = placedByUs;
  bd->can.hoveredWindow = bd->can.viewports && name != "cocoa";
  if (bd->can.viewports) {
    io.BackendFlags |= ImGuiBackendFlags_PlatformHasViewports;
  }

  ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
  platform.Platform_SetClipboardTextFn = setClipboardText;
  platform.Platform_GetClipboardTextFn = getClipboardText;
  platform.Platform_SetImeDataFn = setImeData;
  platform.Platform_OpenInShellFn = [](ImGuiContext*, const char* url) { return SDL_OpenURL(url); };

  updateMonitors();

  bd->mouseCursors[ImGuiMouseCursor_Arrow] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
  bd->mouseCursors[ImGuiMouseCursor_TextInput] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT);
  bd->mouseCursors[ImGuiMouseCursor_ResizeAll] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_MOVE);
  bd->mouseCursors[ImGuiMouseCursor_ResizeNS] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NS_RESIZE);
  bd->mouseCursors[ImGuiMouseCursor_ResizeEW] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_EW_RESIZE);
  bd->mouseCursors[ImGuiMouseCursor_ResizeNESW] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NESW_RESIZE);
  bd->mouseCursors[ImGuiMouseCursor_ResizeNWSE] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NWSE_RESIZE);
  bd->mouseCursors[ImGuiMouseCursor_Hand] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
  bd->mouseCursors[ImGuiMouseCursor_Wait] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_WAIT);
  bd->mouseCursors[ImGuiMouseCursor_Progress] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_PROGRESS);
  bd->mouseCursors[ImGuiMouseCursor_NotAllowed] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NOT_ALLOWED);

  // The main window, which the editor owns, is a viewport like the others, so the code for them is the same
  ImGuiViewport* mainViewport = ImGui::GetMainViewport();
  auto* vd = IM_NEW(ViewportData)();
  vd->window = window;
  vd->windowId = bd->windowId;
  vd->owned = false;
  mainViewport->PlatformUserData = vd;
  setupPlatformHandles(mainViewport, window);
  if (!bd->can.placeWindows) {
    // At its monitor's origin, as the compositor doesn't say where on it the window is
    vd->display = SDL_GetDisplayForWindow(window);
    const SDL_Rect bounds = displayBounds(vd->display);
    vd->virtualPos = {static_cast<float>(bounds.x), static_cast<float>(bounds.y)};
  }

  // A click that focuses a window also clicks what's under it
  SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
  // Drags across windows, as for docking, need the mouse to not be captured automatically (ImGui #5710)
  SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0");
  // SDL #6659
  SDL_SetHint("SDL_BORDERLESS_WINDOWED_STYLE", "0");

  // Registered whatever the driver, ImGui uses them only with ImGuiBackendFlags_PlatformHasViewports, but destroys the
  // main window's data through them
  initViewports();
  return true;
}

void shutdown() {
  Data* bd = backendData();
  IM_ASSERT(bd != nullptr && "No platform backend to shut down, or already shut down?");
  ImGuiIO& io = ImGui::GetIO();

  ImGui::DestroyPlatformWindows();
  if (auto* vd = viewportData(ImGui::GetMainViewport())) {
    IM_DELETE(vd);
    ImGui::GetMainViewport()->PlatformUserData = nullptr;
  }
  if (bd->clipboardText) {
    SDL_free(bd->clipboardText);
  }
  for (SDL_Cursor* cursor : bd->mouseCursors) {
    SDL_DestroyCursor(cursor);
  }
  closeGamepads();

  io.BackendPlatformName = nullptr;
  io.BackendPlatformUserData = nullptr;
  io.BackendFlags &=
      ~(ImGuiBackendFlags_HasMouseCursors | ImGuiBackendFlags_HasSetMousePos | ImGuiBackendFlags_HasGamepad | ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_HasMouseHoveredViewport);
  IM_DELETE(bd);
}

void newFrame() {
  Data* bd = backendData();
  IM_ASSERT(bd != nullptr && "Context or backend not initialized! Did you call ImGuiPlatform::init()?");
  ImGuiIO& io = ImGui::GetIO();

  windowSizeAndFramebufferScale(bd->window, &io.DisplaySize, &io.DisplayFramebufferScale);

#ifdef _WIN32
  bd->wantUpdateMonitors = true; // The work area changes as the task bar is resized (ImGui #8415)
#endif
  if (bd->wantUpdateMonitors) {
    updateMonitors();
  }
  // The main window's place in ImGui's layout, where the compositor places it
  if (!bd->can.placeWindows) {
    ImGuiViewport* mainViewport = ImGui::GetMainViewport();
    followDisplay(mainViewport, viewportData(mainViewport));
  }

  // Time step; the performance counter isn't monotonic everywhere (ImGui #6189)
  static const Uint64 Frequency = SDL_GetPerformanceFrequency();
  Uint64 now = SDL_GetPerformanceCounter();
  if (now <= bd->time) {
    now = bd->time + 1;
  }
  io.DeltaTime = bd->time > 0 ? static_cast<float>(static_cast<double>(now - bd->time) / static_cast<double>(Frequency)) : 1.f / 60.f;
  bd->time = now;

  // The mouse left a window a frame ago, delayed as the enter event for another can come late (ImGui #5012)
  if (bd->mousePendingLeaveFrame && bd->mousePendingLeaveFrame >= ImGui::GetFrameCount() && bd->mouseButtonsDown == 0) {
    bd->mouseWindowId = 0;
    bd->mousePendingLeaveFrame = 0;
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
  }

  // The window under the mouse, while nothing's being dragged
  if (bd->can.hoveredWindow && ImGui::GetDragDropPayload() == nullptr) {
    io.BackendFlags |= ImGuiBackendFlags_HasMouseHoveredViewport;
  } else {
    io.BackendFlags &= ~ImGuiBackendFlags_HasMouseHoveredViewport;
  }

  updateMouseData();
  updateMouseCursor();
  updateGamepads();
}

bool processEvent(const SDL_Event& event) {
  Data* bd = backendData();
  IM_ASSERT(bd != nullptr && "Context or backend not initialized! Did you call ImGuiPlatform::init()?");
  ImGuiIO& io = ImGui::GetIO();
  const bool viewportsEnabled = (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) != 0;

  switch (event.type) {
  case SDL_EVENT_MOUSE_MOTION: {
    ImGuiViewport* viewport = viewportForWindowId(event.motion.windowID);
    if (viewport == nullptr) {
      return false;
    }
    // In ImGui's coordinates, from where the window is
    ImVec2 pos(event.motion.x, event.motion.y);
    if (viewportsEnabled) {
      pos += windowOrigin(viewportData(viewport));
    }
    io.AddMouseSourceEvent(event.motion.which == SDL_TOUCH_MOUSEID ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
    io.AddMousePosEvent(pos.x, pos.y);
    return true;
  }
  case SDL_EVENT_MOUSE_WHEEL: {
    if (viewportForWindowId(event.wheel.windowID) == nullptr) {
      return false;
    }
    io.AddMouseSourceEvent(event.wheel.which == SDL_TOUCH_MOUSEID ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
    io.AddMouseWheelEvent(-event.wheel.x, event.wheel.y);
    return true;
  }
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP: {
    if (viewportForWindowId(event.button.windowID) == nullptr) {
      return false;
    }
    int button = -1;
    switch (event.button.button) {
    case SDL_BUTTON_LEFT:
      button = 0;
      break;
    case SDL_BUTTON_RIGHT:
      button = 1;
      break;
    case SDL_BUTTON_MIDDLE:
      button = 2;
      break;
    case SDL_BUTTON_X1:
      button = 3;
      break;
    case SDL_BUTTON_X2:
      button = 4;
      break;
    default:
      return false;
    }
    const bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    io.AddMouseSourceEvent(event.button.which == SDL_TOUCH_MOUSEID ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
    io.AddMouseButtonEvent(button, down);
    bd->mouseButtonsDown = down ? (bd->mouseButtonsDown | (1 << button)) : (bd->mouseButtonsDown & ~(1 << button));
    return true;
  }
  case SDL_EVENT_TEXT_INPUT: {
    if (viewportForWindowId(event.text.windowID) == nullptr) {
      return false;
    }
    io.AddInputCharactersUTF8(event.text.text);
    return true;
  }
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_KEY_UP: {
    if (viewportForWindowId(event.key.windowID) == nullptr) {
      return false;
    }
    updateKeyModifiers(event.key.mod);
    const ImGuiKey key = keyEventToImGuiKey(event.key.key, event.key.scancode);
    io.AddKeyEvent(key, event.type == SDL_EVENT_KEY_DOWN);
    io.SetKeyEventNativeData(key, static_cast<int>(event.key.key), static_cast<int>(event.key.scancode), static_cast<int>(event.key.scancode));
    return true;
  }
  case SDL_EVENT_DISPLAY_ORIENTATION:
  case SDL_EVENT_DISPLAY_ADDED:
  case SDL_EVENT_DISPLAY_REMOVED:
  case SDL_EVENT_DISPLAY_MOVED:
  case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
  case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
  case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
    bd->wantUpdateMonitors = true;
    return true;
  case SDL_EVENT_WINDOW_MOUSE_ENTER: {
    if (viewportForWindowId(event.window.windowID) == nullptr) {
      return false;
    }
    bd->mouseWindowId = event.window.windowID;
    bd->mousePendingLeaveFrame = 0;
    return true;
  }
  case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
    if (viewportForWindowId(event.window.windowID) == nullptr) {
      return false;
    }
    bd->mousePendingLeaveFrame = ImGui::GetFrameCount() + 1;
    return true;
  }
  case SDL_EVENT_WINDOW_FOCUS_GAINED:
  case SDL_EVENT_WINDOW_FOCUS_LOST: {
    if (viewportForWindowId(event.window.windowID) == nullptr) {
      return false;
    }
    io.AddFocusEvent(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
    return true;
  }
  case SDL_EVENT_WINDOW_DISPLAY_CHANGED: {
    // Wayland: the compositor put a window on another monitor
    ImGuiViewport* viewport = viewportForWindowId(event.window.windowID);
    if (viewport == nullptr) {
      return false;
    }
    if (auto* vd = viewportData(viewport); !bd->can.placeWindows && vd && !vd->popup) {
      followDisplay(viewport, vd);
    }
    return true;
  }
  case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
  case SDL_EVENT_WINDOW_MOVED:
  case SDL_EVENT_WINDOW_RESIZED: {
    ImGuiViewport* viewport = viewportForWindowId(event.window.windowID);
    if (viewport == nullptr) {
      return false;
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
      viewport->PlatformRequestClose = true;
    }
    if (event.type == SDL_EVENT_WINDOW_MOVED) {
      viewport->PlatformRequestMove = true;
    }
    if (event.type == SDL_EVENT_WINDOW_RESIZED) {
      viewport->PlatformRequestResize = true;
    }
    return true;
  }
  case SDL_EVENT_GAMEPAD_ADDED:
  case SDL_EVENT_GAMEPAD_REMOVED:
    bd->wantUpdateGamepads = true;
    return true;
  default:
    return false;
  }
}

} // namespace ImGuiPlatform
