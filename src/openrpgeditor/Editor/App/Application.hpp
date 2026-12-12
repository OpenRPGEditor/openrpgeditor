#pragma once

#include <functional>

#include "Editor/App/Managers/ApplicationThemeManager.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>

#include "Editor/App/Window.hpp"
#include "OREMath/Color.hpp"

#include <optional>

class FirstBootWizard;
class MainWindow;
struct ImFont;

namespace App {
#define kApplicationTitle trNOOP("Open RPG Editor")

enum class ExitStatus : int { Success = 0, Failure = 1 };

class Application {
public:
  void loadSettings();
  void serializeSettings();
  explicit Application();
  ~Application();
  void updateScale();
  void updateGuiColors();
  void requestScaleUpdate() { m_requestScaleUpdate = true; }

  /**
   * Runs frames of their own while the editor's frame is halfway through, as the script debugger does while a script
   * is paused: each frame polls events and draws @p draw, until @p running returns false. The frames have an ImGui
   * context of their own, sharing the editor's fonts, as the editor's context is in the middle of a frame. Closing the
   * window calls @p quit, which should make @p running return false. Afterwards the input the editor's context missed
   * is dropped, so a click that led here doesn't fire again on release.
   */
  void runPausedFrames(const std::function<bool()>& running, const std::function<void()>& draw, const std::function<void()>& quit);

  Application(const Application&) = delete;
  Application(Application&&) = delete;
  Application& operator=(Application other) = delete;
  Application& operator=(Application&& other) = delete;

  ExitStatus run();
  void stop();

  void onEvent(const SDL_WindowEvent& event);
  void onMinimize();
  void onShown();
  void onClose();

  const std::unique_ptr<Window>& getWindow() const { return m_window; }
  Renderer* getRenderer() const { return m_renderer.get(); }

  [[nodiscard]] ImFont* getMainFont() const { return m_mainFont; }
  [[nodiscard]] ImFont* getMonoFont() const { return m_monoFont; }

  const std::filesystem::path& userConfigPath() const { return m_userConfigPath; };

  void handleCrash(std::string trace);

private:
  void updateFonts();
  void initializeImGuiBackends();
  void renderFrame(const Color& clearColor, ImDrawData* drawData);
  ExitStatus m_exitStatus{ExitStatus::Success};
  std::unique_ptr<Renderer> m_renderer;
  std::unique_ptr<Window> m_window{nullptr};

  bool m_running{true};
  bool m_minimized{false};
  std::filesystem::path m_userConfigPath;
  // Held by pointer so this header doesn't pull in the whole editor
  std::unique_ptr<MainWindow> m_mainWindow;
  ImFont* m_mainFont{};
  ImFont* m_monoFont{};
  std::unique_ptr<FirstBootWizard> m_firstBootWizard;
  ApplicationThemeManager m_themeManager;
  // The ImGui context runPausedFrames() draws in, made the first time it's needed
  ImGuiContext* m_pausedContext{nullptr};
  bool m_requestScaleUpdate{false};
  bool m_quitRequested{false};
};

extern Application* APP;

} // namespace App
