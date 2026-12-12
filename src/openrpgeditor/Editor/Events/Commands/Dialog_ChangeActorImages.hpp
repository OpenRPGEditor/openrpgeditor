#pragma once
#include "Database/EventCommands/ChangeActorImage.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Widgets/ImageButtons.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"

struct Dialog_ChangeActorImages : EventCommandDialog<ChangeActorImageCommand> {
  Dialog_ChangeActorImages() = delete;
  explicit Dialog_ChangeActorImages(const std::string& name, const std::shared_ptr<ChangeActorImageCommand>& cmd = nullptr);

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  // Shows the actor's images from the database
  void useActorImages();

  GameObjectBox<ActorPicker> m_actorBox;
  FaceImageButton m_face;
  CharacterImageButton m_character;
  BattlerImageButton m_battler;
};
