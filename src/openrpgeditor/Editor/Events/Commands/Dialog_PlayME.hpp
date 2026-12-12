#pragma once
#include "Database/EventCommands/PlayME.hpp"
#include "Editor/Widgets/AudioEditor.hpp"
#include "Editor/Project/Directory.hpp"
#include "Editor/Events/Commands/IEventDialogController.hpp"
#include "Editor/App/Log.hpp"

namespace fs = std::filesystem;
struct Dialog_PlayME : IEventDialogController {
  Dialog_PlayME() = delete;
  explicit Dialog_PlayME(const std::string& name, const std::shared_ptr<PlayMECommand>& cmd = nullptr)
  : IEventDialogController(name)
  , m_command(cmd) {
    if (cmd == nullptr) {
      m_command.reset(new PlayMECommand());
    }
    m_audioRenderer.emplace(AudioEditor::AudioType::ME, m_command->me);
  }
  std::tuple<bool, bool> draw() override;
  [[nodiscard]] std::shared_ptr<IEventCommand> getCommand() override { return m_command; }

  void setOpen(const bool open) override {
    IEventDialogController::setOpen(open);
    m_audioRenderer->setOpen(open);
  }

private:
  bool m_confirmed{false};
  std::shared_ptr<PlayMECommand> m_command;
  std::optional<AudioEditor> m_audioRenderer;
};
