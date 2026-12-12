#pragma once
#include "Editor/Events/Commands/IEventDialogController.hpp"
#include "Editor/App/Log.hpp"

#include "Database/EventCommands/PlayBGM.hpp"
#include "Editor/Widgets/AudioEditor.hpp"
#include "Editor/Project/Directory.hpp"

namespace fs = std::filesystem;
struct Dialog_PlayBGM : IEventDialogController {
  Dialog_PlayBGM() = delete;
  explicit Dialog_PlayBGM(const std::string& name, const std::shared_ptr<PlayBGMCommand>& cmd = nullptr)
  : IEventDialogController(name)
  , m_command(cmd) {
    if (cmd == nullptr) {
      m_command.reset(new PlayBGMCommand());
    }
    m_audioRenderer.emplace(AudioEditor::AudioType::BGM, m_command->bgm);
  }
  std::tuple<bool, bool> draw() override;
  [[nodiscard]] std::shared_ptr<IEventCommand> getCommand() override { return m_command; }

  void setOpen(const bool open) override {
    IEventDialogController::setOpen(open);
    m_audioRenderer->setOpen(open);
  }

private:
  bool m_confirmed{false};
  std::optional<AudioEditor> m_audioRenderer;
  std::shared_ptr<PlayBGMCommand> m_command;
};
