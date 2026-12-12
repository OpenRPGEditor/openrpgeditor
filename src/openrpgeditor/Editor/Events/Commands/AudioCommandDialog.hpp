#pragma once

#include "Editor/Events/Commands/IEventDialogController.hpp"
#include "Editor/Widgets/AudioEditor.hpp"
#include "Utils/Typename.hpp"

#include <memory>
#include <optional>

/**
 * The dialog of a command that's a single sound, like Play BGM or Change Victory ME: the AudioEditor, editing the
 * sound the command keeps in @p Sound, as a sound of type @p Type.
 */
template <typename Command, AudioEditor::AudioType Type, Audio Command::*Sound>
struct AudioCommandDialog : IEventDialogController {
  explicit AudioCommandDialog(const std::string& name, const std::shared_ptr<Command>& command = nullptr)
  : IEventDialogController(name)
  , m_command(command ? command : std::make_shared<Command>()) {
    m_audioEditor.emplace(Type, (*m_command).*Sound);
  }

  std::tuple<bool, bool> draw() override {
    // The command's type tells its popup apart from the other sound commands'
    if (const auto [closed, confirmed] = m_audioEditor->draw(m_dialogId, type_name<Command>()); closed) {
      m_confirmed = confirmed;
      setOpen(false);
    }
    return {!m_open, m_confirmed};
  }

  [[nodiscard]] std::shared_ptr<IEventCommand> getCommand() override { return m_command; }

  void setOpen(const bool open) override {
    IEventDialogController::setOpen(open);
    m_audioEditor->setOpen(open);
  }

private:
  std::shared_ptr<Command> m_command;
  std::optional<AudioEditor> m_audioEditor;
};
