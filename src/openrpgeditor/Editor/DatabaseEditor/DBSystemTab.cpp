#include "Editor/DatabaseEditor/DBSystemTab.hpp"
#include "Database/Class.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include <orei18n.hpp>

#include <array>
#include <format>
#include <utility>

using namespace std::string_view_literals;

void DBSystemTab::addAudioRow(const Audio& audio, const std::string& type, AudioType audioType) {
  ImGui::TableNextRow();
  {
    ImGui::TableNextColumn();
    if (ImGui::Selectable(type.c_str(), false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {}
    ImGui::TableNextColumn();
    ImGui::Text("%s", audio.name().c_str());
  }
}

void DBSystemTab::draw() {
  if (!m_characterPicker) {
    m_characterPicker.emplace();
  }

  if (!m_boatButtonTexture) {
    m_boatButtonTexture.emplace();
    m_boatButtonTexture->setSize(ImGui::GetDPIScaledValue(48), ImGui::GetDPIScaledValue(48));
    if (!m_boatSheet) {
      m_boatSheet.emplace(m_system->boat().characterName());
    }
    const auto& [uv0, uv1] = m_boatSheet->getRectForCharacter(m_system->boat().characterIndex(), 1);
    Point offset{static_cast<int>(uv0.x() * m_boatSheet->texture().width()), static_cast<int>(uv0.y() * m_boatSheet->texture().height())};
    m_boatButtonTexture->setTexturesToComposite({{m_boatSheet->texture(), {m_boatSheet->characterWidth(), m_boatSheet->characterHeight()}, offset}});
  }
  if (!m_shipButtonTexture) {
    m_shipButtonTexture.emplace();
    m_shipButtonTexture->setSize(ImGui::GetDPIScaledValue(48), ImGui::GetDPIScaledValue(48));
    if (!m_shipSheet) {
      m_shipSheet.emplace(m_system->ship().characterName());
    }
    const auto& [uv0, uv1] = m_shipSheet->getRectForCharacter(m_system->ship().characterIndex(), 1);
    const Point offset{static_cast<int>(uv0.x() * m_shipSheet->texture().width()), static_cast<int>(uv0.y() * m_shipSheet->texture().height())};
    m_shipButtonTexture->setTexturesToComposite({{m_shipSheet->texture(), {m_shipSheet->characterWidth(), m_shipSheet->characterHeight()}, offset}});
  }
  if (!m_airshipButtonTexture) {
    m_airshipButtonTexture.emplace();
    m_airshipButtonTexture->setSize(ImGui::GetDPIScaledValue(48), ImGui::GetDPIScaledValue(48));
    if (!m_airshipSheet) {
      m_airshipSheet.emplace(m_system->airship().characterName());
    }
    const auto& [uv0, uv1] = m_airshipSheet->getRectForCharacter(m_system->airship().characterIndex(), 1);
    const Point offset{static_cast<int>(uv0.x() * m_airshipSheet->texture().width()), static_cast<int>(uv0.y() * m_airshipSheet->texture().height())};
    m_airshipButtonTexture->setTexturesToComposite({{m_airshipSheet->texture(), {m_airshipSheet->characterWidth(), m_airshipSheet->characterHeight()}, offset}});
  }
  if (!m_gameWindowBackground) {
    m_gameWindowBackground.emplace();
  }
  if (m_gameWindowBackground->width() != ImGui::GetDPIScaledValue(94) || m_gameWindowBackground->height() != ImGui::GetDPIScaledValue(94)) {
    m_gameWindowBackground->setSize(ImGui::GetDPIScaledValue(94), ImGui::GetDPIScaledValue(94));
  }

  // The pickers come first so what they change shows up in the same frame
  if (m_actorsPicker) {
    if (const auto [closed, confirmed] = m_actorsPicker->draw(); closed && confirmed) {
      if (m_selectedActor == -1) {
        int actor = m_actorsPicker->selection();
        // We only want on instance of each actor in the party, so check to make sure this actor isn't already in the party
        if (std::ranges::find_if(m_system->partyMembers(), [actor](const auto& partyMember) { return partyMember == actor; }) == m_system->partyMembers().end()) {
          // m_system.partyMembers().emplace_back(actor);
          // m_selectedActor = static_cast<int>(m_system.partyMembers.size() - 1);
        }
      } else {
        // m_system.partyMembers()[m_selectedActor] = m_actorsPicker->selection();
      }
      m_actorsPicker->accept();
    }
  }

  if (m_skillTypePicker) {
    if (const auto [closed, confirmed] = m_skillTypePicker->draw(); closed && confirmed) {
      if (m_selectedSkill == -1) {
        int magicSkill = m_skillTypePicker->selection();
        // We only want on instance of each skill type in the skills list, so check to make sure this type isn't already in the skills list
        if (std::ranges::find_if(m_system->magicSkills(), [magicSkill](const auto& skill) { return skill == magicSkill; }) == m_system->magicSkills().end()) {
          // m_system.magicSkills().emplace_back(magicSkill);
          //  m_selectedSkill = static_cast<int>(m_system.magicSkills().size() - 1);
        }
      } else {
        // m_system.magicSkills()[m_selectedSkill] = m_skillTypePicker->selection();
      }
      m_skillTypePicker->accept();
    }
  }

  if (m_titleImagePicker) {
    if (const auto& [closed, confirmed] = m_titleImagePicker->draw(); closed && confirmed) {
      m_system->setTitle1Name(m_titleImagePicker->selectedImage());
      m_system->setTitle2Name(m_titleImagePicker->selectedImage2());
      m_titleImagePicker->accept();
    }
  }

  if (const auto& [closed, confirmed] = m_characterPicker->draw(); closed) {
    if (confirmed && m_currentSheet != nullptr) {
      if (m_currentSheet == &m_boatSheet.value()) {
        m_system->boat().setCharacterName(m_characterPicker->selectedSheet());
        m_system->boat().setCharacterIndex(m_characterPicker->character());
        m_boatSheet = CharacterSheet(m_system->boat().characterName());
        const auto& [uv0, uv1] = m_boatSheet->getRectForCharacter(m_system->boat().characterIndex(), 1);
        const Point offset{static_cast<int>(uv0.x() * m_boatSheet->texture().width()), static_cast<int>(uv0.y() * m_boatSheet->texture().height())};
        m_boatButtonTexture->setTexturesToComposite({{m_boatSheet->texture(), {m_boatSheet->characterWidth(), m_boatSheet->characterHeight()}, offset}});
      } else if (m_currentSheet == &m_shipSheet.value()) {
        m_system->ship().setCharacterName(m_characterPicker->selectedSheet());
        m_system->ship().setCharacterIndex(m_characterPicker->character());
        m_shipSheet = CharacterSheet(m_system->ship().characterName());
        const auto& [uv0, uv1] = m_shipSheet->getRectForCharacter(m_system->ship().characterIndex(), 1);
        const Point offset{static_cast<int>(uv0.x() * m_shipSheet->texture().width()), static_cast<int>(uv0.y() * m_shipSheet->texture().height())};
        m_shipButtonTexture->setTexturesToComposite({{m_shipSheet->texture(), {m_shipSheet->characterWidth(), m_shipSheet->characterHeight()}, offset}});
      } else if (m_currentSheet == &m_airshipSheet.value()) {
        m_system->airship().setCharacterName(m_characterPicker->selectedSheet());
        m_system->airship().setCharacterIndex(m_characterPicker->character());
        m_airshipSheet = CharacterSheet(m_system->airship().characterName());
        const auto& [uv0, uv1] = m_airshipSheet->getRectForCharacter(m_system->airship().characterIndex(), 1);
        const Point offset{static_cast<int>(uv0.x() * m_airshipSheet->texture().width()), static_cast<int>(uv0.y() * m_airshipSheet->texture().height())};
        m_airshipButtonTexture->setTexturesToComposite({{m_airshipSheet->texture(), {m_airshipSheet->characterWidth(), m_airshipSheet->characterHeight()}, offset}});
      }
      m_currentSheet = nullptr;
    }
    m_characterPicker->setOpen(false);
  }

  if (ImGui::BeginChild("#orpg_system_tab", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
    // Like the MV editor: party, general settings, options and magic skills along the top, then the audio, the menu and
    // motions, and the starting positions and title screen in columns below
    {
      ImGui::HBoxLayout top("##orpg_system_top");
      top.addWidget();
      drawStartingParty();
      top.addWidget();
      {
        ImGui::VBoxLayout column("##orpg_system_general_column");
        column.addWidget();
        drawGameTitle();
        column.addWidget();
        drawVehicleImages();
      }
      top.addWidget();
      drawOptions();
      top.addWidget();
      drawMagicSkills();
    }
    {
      ImGui::HBoxLayout bottom("##orpg_system_bottom");
      bottom.addWidget();
      {
        ImGui::VBoxLayout column("##orpg_system_audio_column");
        column.addWidget();
        drawMusic();
        column.addWidget();
        drawSounds();
      }
      bottom.addWidget();
      {
        ImGui::VBoxLayout column("##orpg_system_menu_column");
        column.addWidget();
        drawMenuCommands();
        column.addWidget();
        drawAttackMotions();
      }
      bottom.addWidget();
      {
        ImGui::VBoxLayout column("##orpg_system_start_column");
        column.addWidget();
        drawStartingPositions();
        column.addWidget();
        drawTitleScreen();
      }
    }
  }
  ImGui::EndChild();
}

namespace {
// The size of a list as wide as widthText and rows tall
ImVec2 listSize(const char* widthText, const int rows) {
  return {ImGui::CalcTextSize(widthText).x, ImGui::GetTextLineHeight() * static_cast<float>(rows) + ImGui::GetStyle().ItemSpacing.y * static_cast<float>(rows * 2)};
}
} // namespace

void DBSystemTab::drawStartingParty() {
  const ImVec2 tableSize = listSize("ABCDEFGKLMNOPQRSTUVW", 8);
  GroupBox group(trNOOP("Starting Party"), "##orpg_system_starting_party");
  if (group.begin()) {
    if (ImGui::BeginTable("##starting_party_list", 1, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, tableSize)) {
      ImGui::TableSetupColumn("Actor");
      ImGui::TableSetupScrollFreeze(1, 1);
      ImGui::TableHeadersRow();

      const auto& actors = m_system->partyMembers();
      for (int i = 0; auto& actor : actors) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(Database::instance()->actorNameOrId(actor).c_str(), m_selectedActor == i, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
          m_selectedActor = i;
          if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
            if (!m_actorsPicker) {
              m_actorsPicker.emplace(trNOOP("Party Member"), Database::instance()->actors->actorList(), m_selectedActor);
            }
            m_actorsPicker->setOpen(true);
          }
        }
        ++i;
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      if (ImGui::Selectable("##orpg_system_tab_party_list_dummy", m_selectedActor == -1, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
        m_selectedActor = -1;
        if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
          if (!m_actorsPicker) {
            m_actorsPicker.emplace(trNOOP("Party Member"), Database::instance()->actors->actorList(), 1);
          }
          m_actorsPicker->setOpen(true);
        }
      }
      if (ImGui::IsKeyPressed(ImGuiKey_Delete) && ImGui::IsWindowFocused() && m_selectedActor != -1) {
        // m_system.partyMembers().erase(m_system.partyMembers().begin() + m_selectedActor);
        //--m_selectedActor;
      }

      ImGui::EndTable();
    }
  }
  group.end();
}

void DBSystemTab::drawGameTitle() {
  ImGui::HBoxLayout layout("##orpg_system_title_layout");
  layout.addWidget();
  GroupBox titleGroup(trNOOP("Game Title"), "##orpg_system_game_title");
  if (titleGroup.begin()) {
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("ABCDEFGKLMNOPQRSTUVWXYZ01ABCDEFGKLMNOPQRSTUVWXYZ01").x);
    if (std::string title = m_system->gameTitle(); ImGui::InputText("##orpg_system_tab_game_title", &title)) {
      m_system->setGameTitle(title);
    }
  }
  titleGroup.end();
  layout.addWidget();
  GroupBox currencyGroup(trNOOP("Currency"), "##orpg_system_currency");
  if (currencyGroup.begin()) {
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("ABCDEFGKLMNOPQRSTUVWXYZ01").x);
    if (std::string currency = m_system->currencyUnit(); ImGui::InputText("##orpg_system_tab_game_currency", &currency)) {
      m_system->setCurrencyUnit(currency);
    }
  }
  currencyGroup.end();
}

void DBSystemTab::drawVehicleImages() {
  if (!m_boatSheet || m_boatSheet->characterName() != m_system->boat().characterName()) {
    m_boatSheet = CharacterSheet(m_system->boat().characterName());
  }

  ImGui::HBoxLayout layout("##orpg_system_vehicles_layout");
  layout.addWidget();
  GroupBox group(trNOOP("Vehicle Images"), "##orpg_system_vehicle_images");
  if (group.begin()) {
    ImGui::HBoxLayout images("##orpg_system_vehicle_images_layout");
    // Double clicking a vehicle opens the character picker for it
    const auto vehicle = [&](const char* title, const char* id, CheckeredCompositeTexture& texture, CharacterSheet& sheet, const Vehicle& data) {
      images.addWidget();
      GroupBox vehicleGroup(title, std::format("{}_group", id));
      if (vehicleGroup.begin() &&
          ImGui::ImageButtonEx(ImGui::GetID(id), texture.get(), ImVec2(texture.size()), {0.f, 0.f}, {1.f, 1.f}, {}, {1.f, 1.f, 1.f, 1.f}, ImGuiButtonFlags_PressedOnDoubleClick)) {
        m_currentSheet = &sheet;
        m_characterPicker->setCharacterInfo(data.characterName(), data.characterIndex());
        m_characterPicker->setOpen(true);
      }
      vehicleGroup.end();
    };
    vehicle(trNOOP("Boat"), "##system_boat_image", *m_boatButtonTexture, *m_boatSheet, m_system->boat());
    vehicle(trNOOP("Ship"), "##system_ship_image", *m_shipButtonTexture, *m_shipSheet, m_system->ship());
    vehicle(trNOOP("Airship"), "##system_airship_image", *m_airshipButtonTexture, *m_airshipSheet, m_system->airship());
  }
  group.end();

  layout.addWidget();
  GroupBox colorGroup(trNOOP("Window Color"), "##orpg_system_window_color");
  if (colorGroup.begin()) {
    m_gameWindowBackground->update(m_system->windowTone()[0], m_system->windowTone()[1], m_system->windowTone()[2]);
    if (ImGui::ImageButtonEx(ImGui::GetID("##game_window_background_button"), *m_gameWindowBackground,
                             ImVec2{static_cast<float>(m_gameWindowBackground->width()), static_cast<float>(m_gameWindowBackground->height())}, ImVec2{0.f, 0.f}, ImVec2{1.f, 1.f}, {},
                             {1.f, 1.f, 1.f, 1.f}, ImGuiButtonFlags_PressedOnDoubleClick)) {
      // TODO: GameWindowColorPickerDialog imp
    }
  }
  colorGroup.end();
}

void DBSystemTab::drawOptions() {
  GroupBox group(trNOOP("Options"), "##orpg_system_options");
  if (group.begin()) {
    const auto option = [](const char* label, const bool value, const auto& set) {
      if (bool checked = value; ImGui::Checkbox(label, &checked)) {
        set(checked);
      }
    };
    option(trNOOP("Use Side-view Battle"), m_system->optSideView(), [this](const bool value) { m_system->setOptSideView(value); });
    option(trNOOP("Start Transparent"), m_system->optTransparent(), [this](const bool value) { m_system->setOptTransparent(value); });
    option(trNOOP("Show Player Followers"), m_system->optFollowers(), [this](const bool value) { m_system->setOptFollowers(value); });
    option(trNOOP("Knockout by Slip Damage"), m_system->optSlipDeath(), [this](const bool value) { m_system->setOptSlipDeath(value); });
    option(trNOOP("Knockout by Floor Damage"), m_system->optFloorDeath(), [this](const bool value) { m_system->setOptFloorDeath(value); });
    option(trNOOP("Display TP in Battle"), m_system->optDisplayTp(), [this](const bool value) { m_system->setOptDisplayTp(value); });
    option(trNOOP("EXP for Reserve Members"), m_system->optExtraExp(), [this](const bool value) { m_system->setOptExtraExp(value); });
  }
  group.end();
}

void DBSystemTab::drawMagicSkills() {
  const ImVec2 tableSize = listSize("ABCDEFGKLMNOPQRSTUVW", 8);
  GroupBox group(trNOOP("[SV] Magic Skills"), "##orpg_system_sv_magic_skills");
  if (group.begin()) {
    if (ImGui::BeginTable("##starting_magic_skills_list", 1, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, tableSize)) {
      ImGui::TableSetupColumn("Skill Type");
      ImGui::TableSetupScrollFreeze(1, 1);
      ImGui::TableHeadersRow();

      const auto& skills = m_system->magicSkills();
      int i = 0;
      for (int skill : skills) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(Database::instance()->skillTypeNameOrId(skill).c_str(), m_selectedSkill == i, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
          m_selectedSkill = i;
          if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
            if (!m_skillTypePicker) {
              m_skillTypePicker.emplace("Skill Type", m_system->skillTypes(), m_selectedSkill);
            }
            m_skillTypePicker->setOpen(true);
          }
        }
        ++i;
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      if (ImGui::Selectable("##orpg_system_tab_party_list_dummy", m_selectedSkill == -1, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
        m_selectedSkill = -1;
        if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
          if (!m_skillTypePicker) {
            m_skillTypePicker.emplace("Skill Type", m_system->skillTypes(), 0);
          }
          m_skillTypePicker->setOpen(true);
        }
      }

      if (ImGui::IsKeyPressed(ImGuiKey_Delete) && ImGui::IsWindowFocused() && m_selectedSkill != -1) {
        // m_system.magicSkills().erase(m_system.magicSkills().begin() + m_selectedSkill);
        // m_selectedSkill--;
      }
      ImGui::EndTable();
    }
  }
  group.end();
}

void DBSystemTab::drawMusic() {
  const ImVec2 tableSize = listSize("ABCDEFGKLMNOPQRSTUVWABCDEFGKLMNOPQRSTUVW", 8);
  GroupBox group(trNOOP("Music"), "##orpg_system_music_files");
  if (group.begin()) {
    if (ImGui::BeginTable("##system_audio_music_list", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY, tableSize)) {
      ImGui::TableSetupColumn(trNOOP("Type"));
      ImGui::TableSetupColumn(trNOOP("File"));
      ImGui::TableSetupScrollFreeze(2, 1);
      ImGui::TableHeadersRow();

      addAudioRow(m_system->titleBgm(), trNOOP("Title"), AudioType::BackgroundMusic);
      addAudioRow(m_system->battleBgm(), trNOOP("Battle"), AudioType::BackgroundMusic);
      addAudioRow(m_system->victoryMe(), trNOOP("Victory"), AudioType::Melody);
      addAudioRow(m_system->defeatMe(), trNOOP("Defeat"), AudioType::Melody);
      addAudioRow(m_system->gameoverMe(), trNOOP("Game Over"), AudioType::Melody);
      addAudioRow(m_system->boat().bgm(), trNOOP("Boat"), AudioType::BackgroundMusic);
      addAudioRow(m_system->ship().bgm(), trNOOP("Ship"), AudioType::BackgroundMusic);
      addAudioRow(m_system->airship().bgm(), trNOOP("Airship"), AudioType::BackgroundMusic);
      ImGui::EndTable();
    }
  }
  group.end();
}

void DBSystemTab::drawSounds() {
  const ImVec2 tableSize = listSize("ABCDEFGKLMNOPQRSTUVWABCDEFGKLMNOPQRSTUVW", 8);
  GroupBox group(trNOOP("Sounds"), "##orpg_system_sound_files");
  if (group.begin()) {
    if (ImGui::BeginTable("##system_audio_sound_list", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY, tableSize)) {
      ImGui::TableSetupColumn(trNOOP("Type"));
      ImGui::TableSetupColumn(trNOOP("File"));
      ImGui::TableSetupScrollFreeze(2, 1);
      ImGui::TableHeadersRow();

      for (int type = 0; const auto& sound : m_system->sounds()) {
        addAudioRow(sound, DecodeEnumName(static_cast<SoundType>(type)), AudioType::SoundEffect);
        ++type;
      }
      ImGui::EndTable();
    }
  }
  group.end();
}

void DBSystemTab::drawMenuCommands() {
  GroupBox group(trNOOP("Menu Commands"), "##orpg_system_menu_commands");
  if (group.begin() && ImGui::BeginTable("##orpg_system_menu_commands_table", 3, ImGuiTableFlags_SizingStretchSame, {listSize("ABCDEFGKLMNOPQRSTUVWABCDEFGKLMNOPQRSTUVW", 0).x, 0})) {
    // In the order the MV editor shows them, which isn't the order of menuCommands
    const std::array<std::pair<const char*, int>, 6> commands{{
        {trNOOP("Item"), 0},
        {trNOOP("Skill"), 1},
        {trNOOP("Equip"), 2},
        {trNOOP("Status"), 3},
        {trNOOP("Formation"), 4},
        {trNOOP("Save"), 5},
    }};
    for (const auto& [label, index] : commands) {
      ImGui::TableNextColumn();
      if (bool enabled = m_system->menuCommands()[index]; ImGui::Checkbox(label, &enabled)) {
        m_system->setMenuCommand(index, enabled);
      }
    }
    ImGui::EndTable();
  }
  group.end();
}

void DBSystemTab::drawAttackMotions() {
  const ImVec2 tableSize = listSize("ABCDEFGKLMNOPQRSTUVWABCDEFGKLMNOPQRSTUVW", 13);
  GroupBox group(trNOOP("[SV] Attack Motions"), "##orpg_system_sv_attack_motions");
  if (group.begin()) {
    if (ImGui::BeginTable("##system_sv_attack_motions_list", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY, tableSize)) {
      ImGui::TableSetupColumn("Type");
      ImGui::TableSetupColumn("Motion");
      ImGui::TableSetupColumn("Image");
      ImGui::TableSetupScrollFreeze(3, 1);
      ImGui::TableHeadersRow();

      const auto& attackMotions = m_system->attackMotions();
      for (int i = 0; const auto& attackMotion : attackMotions) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(i == 0 ? "Bare Hands" : Database::instance()->weaponTypeNameOrId(i).c_str(), i == m_selectedMotion,
                              ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
          m_selectedMotion = i;
          if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
            // TODO: Implement Motion Type dialog
          }
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(DecodeEnumName(attackMotion.type()).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(DecodeEnumName(attackMotion.weaponImageId()).c_str());
        ++i;
      }
      ImGui::EndTable();
    }
  }
  group.end();
}

void DBSystemTab::drawStartingPositions() {
  GroupBox group(trNOOP("Starting Position"), "##orpg_system_start_positions", {ImGui::CalcTextSize("ABCDEFGKLMNOPQRSTUVWXYZABCDEFGKLMNOPQRSTUVWX").x, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_system_start_positions_form");
    // TODO: Map position picker
    const auto position = [&](const char* label, const char* id, const int mapId, const int x, const int y) {
      form.addRow(label);
      ImGui::Button(std::format("{} ({},{})##{}", mapId == 0 ? trNOOP("None") : Database::instance()->mapNameOrId(mapId), x, y, id).c_str(), {-FLT_MIN, 0});
    };
    position(trNOOP("Player"), "player_start_button", m_system->startMapId(), m_system->startX(), m_system->startY());
    position(trNOOP("Boat"), "boat_start_button", m_system->boat().startMapId(), m_system->boat().startX(), m_system->boat().startY());
    position(trNOOP("Ship"), "ship_start_button", m_system->ship().startMapId(), m_system->ship().startX(), m_system->ship().startY());
    position(trNOOP("Airship"), "airship_start_button", m_system->airship().startMapId(), m_system->airship().startX(), m_system->airship().startY());
  }
  group.end();
}

void DBSystemTab::drawTitleScreen() {
  GroupBox group(trNOOP("Title Screen"), "##orpg_system_title_image", {ImGui::CalcTextSize("ABCDEFGKLMNOPQRSTUVWXYZABCDEFGKLMNOPQRSTUVWX").x, 0});
  if (group.begin()) {
    {
      ImGui::FormLayout form("##orpg_system_title_screen_form");
      form.addRow(trNOOP("Images"));
      if (ImGui::Button(std::format("{}##title_images_button", Database::dualImageText(m_system->title1Name(), m_system->title2Name())).c_str(), {-FLT_MIN, 0})) {
        if (!m_titleImagePicker) {
          m_titleImagePicker.emplace(ImagePicker::PickerMode::Title, m_system->title1Name(), m_system->title2Name());
        } else {
          m_titleImagePicker->setImageInfo(m_system->title1Name(), m_system->title2Name());
        }
        m_titleImagePicker->setOpen(true);
      }
    }
    if (bool drawTitle = m_system->optDrawTitle(); ImGui::Checkbox(trNOOP("Draw Game Title"), &drawTitle)) {
      m_system->setOptDrawTitle(drawTitle);
    }
  }
  group.end();
}

std::optional<UndoRecord> DBSystemTab::undoRecord() const {
  // Every tab that edits System shares its record, so switching between them doesn't start a new step
  return UndoRecord::make<System>("system", tr("System"), [] { return &Database::instance()->system.value(); });
}
