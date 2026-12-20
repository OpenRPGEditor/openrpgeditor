#pragma once
#include "Database/Serializable/FileQueue.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"

#include <chrono>
#include <thread>

namespace editor {
class ProjectProgress {
public:
  ProjectProgress(glacier::render::Renderer& renderer, const glacier::Theme& theme, bool visible)
  : m_renderer(renderer)
  , m_theme(theme)
  , m_visible(visible) {
    m_theme.metrics.transitionMs = 0;
  }

  void show(float value, const std::string& label) {
    if (!m_visible)
      return;
    using namespace glacier;
    auto& window = m_renderer.window();
    const auto metrics = window.displayMetrics();
    const auto width = util::min(440.f, metrics.logicalViewportWidth() * .85f);
    const Rect bounds{(metrics.logicalViewportWidth() - width) * .5f, metrics.logicalViewportHeight() * .5f, width, 24};
    m_bar.setValue(value);
    m_bar.setGeometry(bounds);
    m_renderer.beginFrame(m_theme);
    m_renderer.drawText({bounds.x, bounds.y - 32}, label, m_theme.palette.textPrimary);
    m_bar.render(m_renderer, m_theme);
    m_renderer.endFrame();
  }

  void finish() {
    using namespace glacier;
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
        render::InputEvent event;
        while (m_renderer.window().pollEvent(event)) {
          if (event.type == render::InputEventType::Quit) {
            files.reset();
            m_renderer.window().close();
            return;
          }
        }
        const float fraction = status.total ? float(status.completed) / status.total : 0;
        show(30.f + 70.f * fraction, trFormat("Loading {}  ({}/{})", status.path, status.completed, status.total));
        nextFrame = Clock::now() + std::chrono::milliseconds(16);
      }
      if (status.ready)
        files.proc();
      else
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    show(100.f, tr("Opening editor…"));
  }

private:
  glacier::render::Renderer& m_renderer;
  glacier::Theme m_theme;
  bool m_visible;
  glacier::ProgressBar m_bar;
};
} // namespace editor
