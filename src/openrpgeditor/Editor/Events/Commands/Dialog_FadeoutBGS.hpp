#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/FadeoutBGS.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

struct Dialog_FadeoutBGS : EventCommandDialog<FadeoutBGS> {
  Dialog_FadeoutBGS() = delete;
  explicit Dialog_FadeoutBGS(const std::string& name, const std::shared_ptr<FadeoutBGS>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "FadeoutBGS", 29, 5) {
    m_durationGroup.setup(m_command->duration);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup{false, 999, trNOOP("%d seconds")};
};