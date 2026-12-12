#include "Editor/Database/DBEnemiesTab.hpp"
#include "Database/Enemies.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <array>
#include <format>

void DBEnemiesTab::draw() {
  if (!m_enemies) {
    return;
  }

  // The dialog comes first so what it changes shows up in the same frame
  if (m_selectedEnemy) {
    drawDropDialog();
  }

  if (ImGui::BeginChild("#orpg_enemies_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_enemies_editor_enemies", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_enemies->count());
      const auto [selected, maximum] = m_enemyList.draw(ids, m_enemies->count(), m_selectedEnemy ? m_selectedEnemy->id() : 0, [this](const int id) {
        const auto* enemy = m_enemies->enemy(id);
        return std::format("{:04} {}", id, enemy ? enemy->name() : "");
      });
      if (selected) {
        selectEnemy(m_enemies->enemy(*selected));
      }
      if (maximum) {
        const int id = m_selectedEnemy ? m_selectedEnemy->id() : 1;
        m_enemies->resize(*maximum);
        // The selected enemy may have been removed, the last one takes its place
        m_selectedEnemy = nullptr;
        selectEnemy(m_enemies->enemy(std::min(id, m_enemies->count())));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_enemies_editor_enemies_enemy_properties") && m_selectedEnemy) {
      if (ImGui::BeginChild("##orpg_enemies_enemy_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        drawRewards();
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_enemies_enemy_panel_right")) {
        // Action patterns and traits share the column above the note
        const float noteHeight = std::max(ImGui::GetDPIScaledValue(150.f), ImGui::GetContentRegionAvail().y / 4);
        const float listHeight = (ImGui::GetContentRegionAvail().y - noteHeight - ImGui::GetStyle().ItemSpacing.y * 2) / 2;
        m_actionsEditor.draw({-FLT_MIN, listHeight});
        m_traitsEditor.draw({-FLT_MIN, listHeight});
        GroupBox noteGroup(trNOOP("Note"), "##orpg_enemies_note_group", {-FLT_MIN, -FLT_MIN});
        if (noteGroup.begin()) {
          if (std::string note = m_selectedEnemy->note(); ImGui::InputTextMultiline(std::format("##orpg_database_enemies_note{}", m_selectedEnemy->id()).c_str(), &note, {-FLT_MIN, -FLT_MIN})) {
            m_selectedEnemy->setNote(note);
          }
        }
        noteGroup.end();
      }
      ImGui::EndChild();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBEnemiesTab::selectEnemy(Enemy* enemy) {
  if (enemy == m_selectedEnemy) {
    return;
  }
  m_selectedEnemy = enemy;
  m_traitsEditor.setTraits(enemy ? &enemy->traits() : nullptr);
  m_actionsEditor.setActions(enemy ? &enemy->actions() : nullptr);
  // The battler is loaded again for the new enemy
  m_characterSheet.reset();
  m_characterButtonTexture.reset();
}

void DBEnemiesTab::drawGeneralSettings() {
  if (!m_characterSheet) {
    m_characterSheet.emplace(m_selectedEnemy->battlerName());
  }
  if (!m_characterButtonTexture) {
    m_characterButtonTexture.emplace();
    m_characterButtonTexture->setSize(340, 200);
    const auto& [uv0, uv1] = m_characterSheet->getRectForCharacter(m_selectedEnemy->battlerHue());
    const Point offset{static_cast<int>(uv0.x() * m_characterSheet->texture().width()), static_cast<int>(uv0.y() * m_characterSheet->texture().height())};
    m_characterButtonTexture->setTexturesToComposite({{m_characterSheet->texture(), {m_characterSheet->characterWidth(), m_characterSheet->characterHeight()}, offset}});
  }

  GroupBox group(trNOOP("General Settings"), "##orpg_enemies_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    {
      ImGui::FormLayout form("##orpg_enemies_general_settings_form");
      form.addRow(trNOOP("Name"));
      if (std::string name = m_selectedEnemy->name(); ImGui::InputText(std::format("##orpg_enemies_editor_name{}", m_selectedEnemy->id()).c_str(), &name)) {
        m_selectedEnemy->setName(name);
      }
      form.addRow(trNOOP("Image"));
      ImGui::ImageButtonEx(ImGui::GetID("##orpg_database_enemies_image"), m_characterButtonTexture->get(), ImVec2(m_characterButtonTexture->size()), {0.f, 0.f}, {1.f, 1.f}, {}, {1.f, 1.f, 1.f, 1.f},
                           ImGuiButtonFlags_PressedOnDoubleClick);
    }

    struct Parameter {
      const char* name;
      int minimum;
      int maximum;
    };
    // In the order of params, with the limits the MV editor uses
    const std::array<Parameter, 8> parameters{{
        {trNOOP("Max HP"), 1, 999999},
        {trNOOP("Max MP"), 0, 9999},
        {trNOOP("Attack"), 1, 999},
        {trNOOP("Defense"), 1, 999},
        {trNOOP("M.Attack"), 1, 999},
        {trNOOP("M.Defense"), 1, 999},
        {trNOOP("Agility"), 1, 999},
        {trNOOP("Luck"), 1, 999},
    }};
    if (ImGui::BeginTable("##orpg_enemies_parameters", 4, ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("##label1", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("##value1", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("##label2", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("##value2", ImGuiTableColumnFlags_WidthStretch);
      for (int index = 0; const auto& [name, minimum, maximum] : parameters) {
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (int value = m_selectedEnemy->param(index); ImGui::SpinInt(std::format("##orpg_database_enemy_param{}", index).c_str(), &value)) {
          m_selectedEnemy->setParam(index, std::clamp(value, minimum, maximum));
        }
        ++index;
      }
      ImGui::EndTable();
    }
  }
  group.end();
}

void DBEnemiesTab::drawRewards() {
  GroupBox group(trNOOP("Rewards"), "##orpg_enemies_rewards", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_enemies_rewards_form");
    form.addRow(trNOOP("EXP"));
    if (int exp = m_selectedEnemy->exp(); ImGui::SpinInt(std::format("##orpg_database_enemy_exp{}", m_selectedEnemy->id()).c_str(), &exp)) {
      m_selectedEnemy->setExp(std::clamp(exp, 0, 9999999));
    }
    form.addRow(trNOOP("Gold"));
    if (int gold = m_selectedEnemy->gold(); ImGui::SpinInt(std::format("##orpg_database_enemy_gold{}", m_selectedEnemy->id()).c_str(), &gold)) {
      m_selectedEnemy->setGold(std::clamp(gold, 0, 9999999));
    }
    // Each drop opens the dialog with what it currently drops
    for (int index = 0; index < static_cast<int>(m_selectedEnemy->dropItems().size()); ++index) {
      const auto& drop = m_selectedEnemy->dropItems()[index];
      form.addRow(index == 0 ? trNOOP("Drop Items") : "");
      const std::string label = drop.kind() > 0 ? std::format("{} 1/{}", getDropString(index, drop.kind()), drop.denominator()) : "";
      if (ImGui::Button(std::format("{}##orpg_database_enemy_drop{}", label, index).c_str(), {-FLT_MIN, 0})) {
        m_dropIndex = index;
        m_dropSelection = drop.kind();
        m_dropDenominator = std::max(1, drop.denominator());
        m_item = {1, 1, 1};
        if (drop.kind() > 0) {
          m_item[drop.kind() - 1] = drop.dataId();
        }
        m_dropDialogOpen = true;
      }
    }
  }
  group.end();
}

void DBEnemiesTab::drawDropDialog() {
  if (!m_dropDialogOpen) {
    return;
  }

  if (m_dropDialog.begin(trNOOP("Drop Item"), m_dropDialogOpen)) {
    // The pickers come first so what they change shows up in the same frame
    if (item_picker) {
      if (const auto [closed, confirmed] = item_picker->draw(); closed) {
        if (confirmed) {
          m_item[0] = item_picker->selection();
        }
        item_picker.reset();
      }
    }
    if (weapon_picker) {
      if (const auto [closed, confirmed] = weapon_picker->draw(); closed) {
        if (confirmed) {
          m_item[1] = weapon_picker->selection();
        }
        weapon_picker.reset();
      }
    }
    if (armor_picker) {
      if (const auto [closed, confirmed] = armor_picker->draw(); closed) {
        if (confirmed) {
          m_item[2] = armor_picker->selection();
        }
        armor_picker.reset();
      }
    }

    GroupBox dropGroup(trNOOP("Drop"), "##orpg_dropitem_group", {-FLT_MIN, 0});
    if (dropGroup.begin() && ImGui::BeginTable("##orpg_dropitem_table", 2, ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("##kind", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
      // A radio button picks the kind of drop and the button next to it picks what's dropped
      const auto row = [&](const char* label, const int kind, const std::string& name, const auto& openPicker) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::RadioButton(label, m_dropSelection == kind)) {
          m_dropSelection = kind;
        }
        ImGui::TableNextColumn();
        if (kind == 0) {
          return;
        }
        ImGui::BeginDisabled(m_dropSelection != kind);
        if (ImGui::Button(std::format("{}##orpg_dropitem_{}", m_dropSelection == kind ? name : "", kind).c_str(), {-FLT_MIN, 0})) {
          openPicker();
        }
        ImGui::EndDisabled();
      };
      row(trNOOP("None"), 0, "", [] {});
      row(trNOOP("Item"), 1, Database::instance()->itemNameOrId(m_item[0]), [this] {
        item_picker = ItemPicker(Database::instance()->items->items(), m_item[0]);
        item_picker->setOpen(true);
      });
      row(trNOOP("Weapon"), 2, Database::instance()->weaponNameOrId(m_item[1]), [this] {
        weapon_picker = WeaponPicker(Database::instance()->weapons->weaponList(), m_item[1]);
        weapon_picker->setOpen(true);
      });
      row(trNOOP("Armor"), 3, Database::instance()->armorNameOrId(m_item[2]), [this] {
        armor_picker = ArmorPicker(Database::instance()->armors->armorList(), m_item[2]);
        armor_picker->setOpen(true);
      });
      ImGui::EndTable();
    }
    dropGroup.end();

    GroupBox probabilityGroup(trNOOP("Probability"), "##orpg_dropitem_probability", {-FLT_MIN, 0});
    if (probabilityGroup.begin()) {
      ImGui::BeginDisabled(m_dropSelection < 1);
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("1 /");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::SpinInt("##orpg_dropitem_denom", &m_dropDenominator)) {
        m_dropDenominator = std::clamp(m_dropDenominator, 1, 1000);
      }
      ImGui::EndDisabled();
    }
    probabilityGroup.end();

    if (const auto button = m_dropDialog.end(); button == ModalDialog::Button::Ok) {
      auto& drop = m_selectedEnemy->dropItems().at(m_dropIndex);
      drop.setKind(m_dropSelection);
      drop.setDataId(m_dropSelection > 0 ? m_item[m_dropSelection - 1] : 0);
      drop.setDenominator(m_dropDenominator);
      m_dropDialogOpen = false;
    } else if (button == ModalDialog::Button::Cancel) {
      m_dropDialogOpen = false;
    }
  }
}

std::string DBEnemiesTab::getDropString(const int dropIndex, const int kindId) const {
  switch (kindId) {
  case 1:
    return Database::instance()->itemNameOrId(m_selectedEnemy->dropItems().at(dropIndex).dataId());
  case 2:
    return Database::instance()->weaponNameOrId(m_selectedEnemy->dropItems().at(dropIndex).dataId());
  case 3:
    return Database::instance()->armorNameOrId(m_selectedEnemy->dropItems().at(dropIndex).dataId());
  default:
    break;
  }
  return "WAT";
}

std::optional<UndoRecord> DBEnemiesTab::undoRecord() const {
  if (!m_selectedEnemy) {
    return std::nullopt;
  }
  const int id = m_selectedEnemy->id();
  return UndoRecord::make<Enemy>(std::format("enemy:{}", id), trFormat("Enemy {:04}", id), [id] { return Database::instance()->enemies->enemy(id); });
}
