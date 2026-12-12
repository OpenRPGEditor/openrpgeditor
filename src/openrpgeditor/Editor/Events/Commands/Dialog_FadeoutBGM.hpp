#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/FadeoutBGM.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

struct Dialog_FadeoutBGM : EventCommandDialog<FadeoutBGM> {
  Dialog_FadeoutBGM() = delete;
  explicit Dialog_FadeoutBGM(const std::string& name, const std::shared_ptr<FadeoutBGM>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "FadeoutBGM", 29, 5) {
    m_durationGroup.setup(m_command->duration);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup{false, 999, trNOOP("%d seconds")};
};