#pragma once
#include "Database/Animation.hpp"
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeClass.hpp"
#include "Database/EventCommands/ShowAnimation.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ShowAnimation : EventCommandDialog<ShowAnimationCommand> {
  Dialog_ShowAnimation() = delete;
  explicit Dialog_ShowAnimation(const std::string& name, const std::shared_ptr<ShowAnimationCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShowAnimation", 36, 7) {
    m_character = m_command->character;
    m_animationBox.setup(m_command->animation);
    m_waitCompletion = m_command->waitForCompletion;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  bool m_waitCompletion;
  GameObjectBox<AnimationPicker> m_animationBox;
  int m_character;
};