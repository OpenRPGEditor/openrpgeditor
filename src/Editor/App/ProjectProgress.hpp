#pragma once
#include "Database/Serializable/FileQueue.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <thread>

namespace editor {
class ProjectProgress {
public:
  ProjectProgress(glacier::render::Renderer& renderer, const glacier::Theme& theme, bool visible, std::function<void()> paintMain)
  : m_renderer(renderer)
  , m_theme(theme)
  , m_visible(visible)
  , m_paintMain(std::move(paintMain)) {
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

    auto& window = m_renderer.window();
    while (!done.load()) {
      glacier::render::InputEvent event;
      while (window.pollEvent(event)) {
        if (event.type == glacier::render::InputEventType::Quit) {
          window.close();
          return false;
        }
      }

      show(0, glacier::tr("Loading project…"));
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    return true;
  }

  void finish() {
    auto& files = FileQueue::instance();
    if (!m_visible) {
      files.wait();
      return;
    }

    using Clock = std::chrono::steady_clock;
    auto nextFrame = Clock::now();
    while (files.hasTasks()) {
      const auto status = files.snapshot();
      if (Clock::now() >= nextFrame) {
        glacier::render::InputEvent event;
        while (m_renderer.window().pollEvent(event)) {
          if (event.type == glacier::render::InputEventType::Quit) {
            files.reset();
            m_renderer.window().close();
            return;
          }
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
  glacier::render::Renderer& m_renderer;
  glacier::Theme m_theme;
  bool m_visible;
  std::function<void()> m_paintMain;
  glacier::ProgressBar m_bar;
};
} // namespace editor
