#ifndef ORE_PROJECT_PROGRESS_HPP
#define ORE_PROJECT_PROGRESS_HPP

#include "Database/Serializable/FileQueue.hpp"
#include "Editor/App/EditorExit.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ProjectProgress.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"
#include <memory>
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
  : m_renderer(&renderer)
  , m_theme(std::move(theme))
  , m_paintMain(std::move(paintMain))
  , m_exit(exit) {
    if (!visible) {
      return;
    }

    m_theme.metrics.transitionMs = 0;
    auto form = std::make_unique<glacier::JsonLayout>();
    FormBindings fields(*form, "ProjectProgress");
    if (fields.load<glacier::generated::PROJECT_PROGRESS>()) {
      fields.bind(m_message, "message");
      fields.bind(m_bar, "progress");
    }

    if (fields.valid()) {
      m_panel = std::move(form);
    } else {
      // A broken external form must not interrupt a project load.
      m_panel = std::make_unique<glacier::Widget>();
      auto* column = m_panel->setLayout<glacier::VBoxLayout>();
      column->setMargins(glacier::Margins::uniform(14));
      column->setSpacing(6);
      m_message = m_panel->emplaceChild<glacier::MultiLineLabel>();
      m_message->setWordWrap(true);
      m_bar = m_panel->emplaceChild<glacier::ProgressBar>();
      m_bar->setMinimumSize({.width = 0, .height = 24});
      column->addWidget(m_message);
      column->addWidget(m_bar);
    }
  }

  [[nodiscard]] const glacier::Widget* panel() const {
    return m_panel.get();
  }

  void show(float value, const std::string& label) {
    if (!m_panel) {
      return;
    }

    const auto& metrics = m_renderer->window().displayMetrics();
    const auto width = metrics.logicalViewportWidth();
    const auto height = metrics.logicalViewportHeight();
    const auto span = glacier::util::min(468.F, width * .85F);
    m_message->setText(label);
    m_bar->setValue(value);

    // Measure after wrapping at the viewport width so the current file
    // and the percentage stay on separate rows at high interface scales.
    m_panel->setGeometry({.x = 0, .y = 0, .width = span, .height = 82});
    const float extra = glacier::util::max(0.F, m_bar->minimumSize().height - m_bar->sizeHint().height);
    const float extent = glacier::util::clamp(m_panel->sizeHint().height + extra, glacier::util::min(82.F, height), height);
    const glacier::Rect bounds{.x = (width - span) * .5F, .y = (height - extent) * .5F, .width = span, .height = extent};
    m_panel->setGeometry(bounds);
    m_renderer->beginFrame(m_theme);
    m_paintMain();
    m_renderer->drawDropShadow(bounds, m_theme.metrics.cornerRadius);
    m_renderer->drawRect(bounds, m_theme.palette.windowBg, m_theme.palette.border, m_theme.metrics.cornerRadius);
    m_panel->render(*m_renderer, m_theme);
    if (m_exit != nullptr) {
      m_exit->render(*m_renderer, m_theme);
    }

    m_renderer->endFrame();
  }

  template <class Read>
  bool readProject(Read read) {
    if (!m_panel) {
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
    if (!m_panel) {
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

        const float fraction = status.total > 0 ? static_cast<float>(status.completed) / static_cast<float>(status.total) : 0.F;
        show(30.F + (70.F * fraction), glacier::trFormat("Loading {}  ({}/{})", status.path, status.completed, status.total));
        nextFrame = Clock::now() + std::chrono::milliseconds(16);
      }

      if (status.ready) {
        files.proc();
      } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }

    show(100.F, glacier::tr("Opening editor…"));
  }

private:
  bool poll() {
    auto& window = m_renderer->window();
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

  glacier::render::Renderer* m_renderer;
  glacier::Theme m_theme;
  std::function<void()> m_paintMain;
  ExitOverlay* m_exit{};
  std::unique_ptr<glacier::Widget> m_panel;
  glacier::MultiLineLabel* m_message{};
  glacier::ProgressBar* m_bar{};
};
} // namespace editor

#endif
