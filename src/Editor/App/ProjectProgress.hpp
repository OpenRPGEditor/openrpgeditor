#pragma once
#include "Database/Serializable/FileQueue.hpp"
#include "Editor/App/EditorExit.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"
#include <string>
#include <utility>

#include <atomic>
#include <chrono>
#include <functional>
#include <thread>

namespace editor {
class ProjectProgress {
public:
  ProjectProgress(glacier::render::Renderer& renderer, glacier::Theme theme, bool visible, std::function<void()> paintMain, ExitOverlay* exit = nullptr)
  : m_renderer(renderer)
  , m_theme(std::move(theme))
  , m_visible(visible)
  , m_paintMain(std::move(paintMain))
  , m_exit(exit) {
    m_theme.metrics.transitionMs = 0;
  }

  void show(float value, const std::string& label) {
    if (!m_visible) {
      return;
    }

    auto& window = m_renderer.window();
    const auto metrics = window.displayMetrics();
    const auto width = glacier::util::min(440.f, metrics.logicalViewportWidth() * .85f);
    const glacier::Rect bounds{(metrics.logicalViewportWidth() - width) * .5f, metrics.logicalViewportHeight() * .5f, width, 24};
    m_bar.setValue(value);
    m_bar.setGeometry(bounds);
    m_renderer.beginFrame(m_theme);
    m_paintMain();
    const glacier::Rect panel{bounds.x - 14, bounds.y - 44, bounds.width + 28, bounds.height + 58};
    m_renderer.drawDropShadow(panel, m_theme.metrics.cornerRadius);
    m_renderer.drawRect(panel, m_theme.palette.windowBg, m_theme.palette.border, m_theme.metrics.cornerRadius);
    m_renderer.pushClipRect({bounds.x, bounds.y - 40, bounds.width, 40});
    m_renderer.drawText({bounds.x, bounds.y - 32}, label, m_theme.palette.textPrimary);
    m_renderer.popClipRect();
    m_bar.render(m_renderer, m_theme);
    if (m_exit != nullptr) {
      m_exit->render(m_renderer, m_theme);
    }

    m_renderer.endFrame();
  }

  template <class Read>
  bool readProject(Read read) {
    if (!m_visible) {
      read();
      return true;
    }

    std::atomic_bool done{};
    std::jthread worker([&] {
      read();
      done.store(true);
    });

    while (!done.load() || (m_exit != nullptr && m_exit->active())) {
      if (!poll()) {
        return false;
      }

      show(0, glacier::tr("Loading project…"));
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    return m_exit == nullptr || !m_exit->confirmed();
  }

  void finish() {
    auto& files = FileQueue::instance();
    if (!m_visible) {
      files.wait();
      return;
    }

    using Clock = std::chrono::steady_clock;
    auto nextFrame = Clock::now();
    while (files.hasTasks() || (m_exit != nullptr && m_exit->active())) {
      const auto status = files.snapshot();
      if (Clock::now() >= nextFrame) {
        if (!poll()) {
          files.reset();
          return;
        }

        const float fraction = status.total ? float(status.completed) / status.total : 0;
        show(30.f + 70.f * fraction, glacier::trFormat("Loading {}  ({}/{})", status.path, status.completed, status.total));
        nextFrame = Clock::now() + std::chrono::milliseconds(16);
      }

      if (status.ready) {
        files.proc();
      } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }

    show(100.f, glacier::tr("Opening editor…"));
  }

private:
  bool poll() {
    auto& window = m_renderer.window();
    const auto metrics = window.displayMetrics();
    const glacier::Rect area{.x = 0, .y = 0, .width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
    glacier::render::InputEvent event;
    while (window.pollEvent(event)) {
      if (m_exit != nullptr && m_exit->handle(event, area)) {
        if (m_exit->confirmed()) {
          return false;
        }

        continue;
      }

      if (event.type == glacier::render::InputEventType::Quit) {
        window.close();
        return false;
      }
    }

    return window.isOpen() && (m_exit == nullptr || !m_exit->confirmed());
  }

  glacier::render::Renderer& m_renderer;
  glacier::Theme m_theme;
  bool m_visible;
  std::function<void()> m_paintMain;
  ExitOverlay* m_exit{};
  glacier::ProgressBar m_bar;
};
} // namespace editor
