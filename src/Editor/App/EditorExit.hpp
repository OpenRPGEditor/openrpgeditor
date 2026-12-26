#ifndef EDITOR_APP_EDITOR_EXIT_HPP
#define EDITOR_APP_EDITOR_EXIT_HPP

#include "Editor/App/NoticeDialog.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/dialogs/ModalStack.hpp"

#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include <functional>
#include <optional>
#include <string>

namespace editor {
// Nested event loops can pass input to the exit prompt without closing their own dialogs.
class ExitOverlay {
public:
  ExitOverlay() = default;
  virtual ~ExitOverlay() = default;
  ExitOverlay(const ExitOverlay&) = delete;
  ExitOverlay(ExitOverlay&&) = delete;
  ExitOverlay& operator=(const ExitOverlay&) = delete;
  ExitOverlay& operator=(ExitOverlay&&) = delete;

  [[nodiscard]] bool active() const {
    return m_waiting || !m_modals.empty();
  }

  [[nodiscard]] bool confirmed() const {
    return m_confirmed;
  }

  [[nodiscard]] const glacier::Dialog* activeDialog() const {
    return m_modals.top();
  }

  [[nodiscard]] bool waiting() const {
    return m_waiting;
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport, bool nested = true) {
    using enum glacier::render::InputEventType;
    if (m_confirmed || m_waiting) {
      return true;
    }

    if (event.type == Quit) {
      if (!active()) {
        request(nested);
      }

      return true;
    }

    return m_modals.handle(event, viewport);
  }

  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    m_modals.render(renderer, theme);
  }

protected:
  glacier::ModalStack m_modals;
  bool m_confirmed{};
  bool m_waiting{};

private:
  virtual void request(bool nested) = 0;
};

class EditorExit final : public ExitOverlay {
public:
  struct State {
    std::string project;
    bool modified{};
    bool dialog{};
  };

  std::function<State()> inspect;
  // A pending save is polled from the UI loop just like an active Git write.
  std::function<std::optional<std::string>()> save;
  std::function<bool()> writing;

  [[nodiscard]] bool saving() const {
    return m_saving;
  }

  void cancelWait() {
    m_waiting = false;
    m_save = false;
  }

  void poll() {
    if (m_waiting && (!writing || !writing())) {
      m_waiting = false;
      finish(m_save);
    }
  }

private:
  void present() {
    m_modals.push(m_prompt, [this](const glacier::render::InputEvent& event, glacier::Rect area) {
      m_prompt.handle(event, area);
    });
  }

  void request(bool nested) override {
    const auto state = inspect ? inspect() : State{};
    const bool warn = nested || state.dialog;
    if (state.modified) {
      m_prompt.askToSave(
          state.project,
          [this] {
            finish(true);
          },
          [this] {
            finish(false);
          },
          warn);
    } else if (warn) {
      m_prompt.show(
          glacier::tr("Quit OpenRPGEditor"), glacier::tr("Close all windows and quit?"), glacier::tr("Unapplied changes in dialogs and unsaved changes in separate tools will be lost."),
          [this] {
            finish(false);
          },
          {}, glacier::tr("Quit"));
    } else {
      finish(false);
      return;
    }

    present();
  }

  void finish(bool saveChanges) {
    // A Git write must finish before saving or destroying the project.
    if (writing && writing()) {
      m_waiting = true;
      m_save = saveChanges;
      return;
    }

    if (saveChanges) {
      m_saving = true;
      const auto error = save ? save() : glacier::tr("Saving is unavailable.");
      m_saving = false;
      if (!error) {
        m_waiting = true;
        m_save = true;
        return;
      }

      if (!error->empty()) {
        m_prompt.show(glacier::tr("Save Project"), glacier::tr("Could not save all changes."), *error);
        present();
        return;
      }
    }

    m_confirmed = true;
  }

  NoticeDialog m_prompt;
  bool m_save{};
  bool m_saving{};
};
} // namespace editor

#endif
