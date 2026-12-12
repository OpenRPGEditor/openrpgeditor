#include "Editor/Events/Commands/Dialog_ChangeActorImages.hpp"

#include "Database/Database.hpp"
#include "Editor/Graphics/FaceSheet.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

Dialog_ChangeActorImages::Dialog_ChangeActorImages(const std::string& name, const std::shared_ptr<ChangeActorImageCommand>& cmd)
: EventCommandDialog(name, cmd, "ChangeActorImages", 80, 8) {
  m_actorBox.setup(m_command->actor);
  if (!cmd) {
    // A new command starts with the actor's images from the database
    useActorImages();
  } else {
    m_face.set(m_command->facePicture, m_command->faceIndex);
    m_character.set(m_command->charPicture, m_command->charIndex);
    m_battler.set(m_command->battlerPicture);
  }
}

void Dialog_ChangeActorImages::useActorImages() {
  if (const auto* actor = Database::instance()->actors->actor(m_actorBox.id())) {
    m_face.set(actor->faceName(), actor->faceIndex());
    m_character.set(actor->characterName(), actor->characterIndex());
    m_battler.set(actor->battlerName());
  }
}

void Dialog_ChangeActorImages::drawPickers() {
  m_face.drawPicker();
  m_character.drawPicker();
  m_battler.drawPicker();
}

void Dialog_ChangeActorImages::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_actor_images_actor_group", {-1, 0});
  if (actorGroupBox.begin() && m_actorBox.draw()) {
    // Another actor starts with its own images
    useActorImages();
  }
  actorGroupBox.end();

  const ImVec2 imageSize = ImGui::GetDPIScaledSize(FaceSheet::faceWidth(), FaceSheet::faceHeight());
  GroupBox imagesGroup(trNOOP("Images"), "##change_actor_images_images_group", {-1, 0});
  if (imagesGroup.begin()) {
    ImGui::HBoxLayout imagesLayout("##change_actor_images_images_layout", {-1, 0}, 0);
    GroupBox faceGroup(trNOOP("Face"), "##change_actor_images_face_group");
    if (faceGroup.begin()) {
      m_face.draw("##face_image", imageSize);
    }
    faceGroup.end();
    GroupBox characterGroup(trNOOP("Character"), "##change_actor_images_character_group");
    if (characterGroup.begin()) {
      m_character.draw("##char_image", imageSize);
    }
    characterGroup.end();
    GroupBox battlerGroup(trNOOP("[SV] Battler"), "##change_actor_images_battler_group");
    if (battlerGroup.begin()) {
      m_battler.draw("##battler_image", imageSize);
    }
    battlerGroup.end();
  }
  imagesGroup.end();
}

void Dialog_ChangeActorImages::save() {
  m_command->actor = m_actorBox.id();
  m_command->facePicture = m_face.sheet();
  m_command->faceIndex = m_face.index();
  m_command->charPicture = m_character.sheet();
  m_command->charIndex = m_character.index();
  m_command->battlerPicture = m_battler.image();
}
