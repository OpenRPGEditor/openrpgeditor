#include "Editor/App/Window.hpp"
#include "Editor/App/Log.hpp"

#include <nlohmann/json.hpp>
#include <SDL3/SDL.h>

namespace App {

void to_json(nlohmann::ordered_json& j, const Window::Settings& s) {
  j = {
      {"x", s.x}, {"y", s.y}, {"width", s.width}, {"height", s.height}, {"maximized", s.maximized},
  };
}

void from_json(const nlohmann::ordered_json& j, Window::Settings& s) {
  s.x = j.value("x", s.x);
  s.y = j.value("y", s.y);
  s.width = j.value("width", s.width);
  s.height = j.value("height", s.height);
  s.maximized = j.value("maximized", s.maximized);
}

Window::Window(const Settings& settings, Renderer& renderer)
: m_renderer(renderer) {
  /* Create the window as hidden so we can secretly configure it */
  m_window = SDL_CreateWindow(settings.title.c_str(), settings.width, settings.height, SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE);

  /* Set the size from the settings scaled to the user's DPI settings */
  setWindowPosition(settings.x, settings.y);

  if (settings.maximized) {
    setMaximized();
  }

  m_title = settings.title;
  m_claimed = SDL_ClaimWindowForGPUDevice(m_renderer.device(), m_window);
  if (!m_claimed) {
    APP_ERROR("Failed to claim window for GPU device: {}", SDL_GetError());
    return;
  }

  // We present at most once per frame and the UI doesn't need to be throttled by the display
  if (SDL_WindowSupportsGPUPresentMode(m_renderer.device(), m_window, SDL_GPU_PRESENTMODE_MAILBOX)) {
    SDL_SetGPUSwapchainParameters(m_renderer.device(), m_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_MAILBOX);
  }
}

Window::~Window() {
  if (m_claimed) {
    SDL_ReleaseWindowFromGPUDevice(m_renderer.device(), m_window);
  }
  SDL_DestroyWindow(m_window);
}

SDL_Window* Window::getNativeWindow() const { return m_window; }

SDL_GPUTextureFormat Window::swapchainFormat() const { return SDL_GetGPUSwapchainTextureFormat(m_renderer.device(), m_window); }

int Window::getWidth() const {
  int width{};
  SDL_GetWindowSize(m_window, &width, nullptr);
  return width;
}

int Window::getHeight() const {
  int height{};
  SDL_GetWindowSize(m_window, nullptr, &height);
  return height;
}

void Window::setMaximized() { SDL_MaximizeWindow(m_window); }

void Window::setWindowSize(int width, int height) { SDL_SetWindowSize(m_window, width, height); }

int Window::getPositionX() const {
  int x{};
  SDL_GetWindowPosition(m_window, &x, nullptr);
  return x;
}
int Window::getPositionY() const {
  int y{};
  SDL_GetWindowPosition(m_window, nullptr, &y);
  return y;
}

void Window::setWindowPosition(int x, int y) { SDL_SetWindowPosition(m_window, x, y); }

} // namespace App
