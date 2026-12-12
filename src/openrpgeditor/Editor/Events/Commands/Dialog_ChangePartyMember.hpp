#pragma once
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangePartyMember.hpp"
#include "Database/States.hpp"

struct Dialog_ChangePartyMember : EventCommandDialog<ChangePartyMemberCommand> {
  Dialog_ChangePartyMember() = delete;
  explicit Dialog_ChangePartyMember(const std::string& name, const std::shared_ptr<ChangePartyMemberCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangePartyMember", 29, 7) {
    m_actorBox.setup(m_command->member);
    m_operationGroup.setup(static_cast<int>(m_command->operation));
    m_isInit = m_command->initialize;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  OperationGroup m_operationGroup{trNOOP("Add"), trNOOP("Remove")};
  GameObjectBox<ActorPicker> m_actorBox;
  bool m_isInit;
};