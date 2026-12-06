#include "Editor/DatabaseEditor/DBSkillsTab.hpp"
#include "Database/Skills.hpp"
#include "Editor/Application.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/DatabaseEditor/DBWidgets.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include <orei18n.hpp>

#include <algorithm>
#include <format>

void DBSkillsTab::draw() {
  if (!m_skills) {
    return;
  }

  // The picker comes first so what it changes shows up in the same frame
  if (m_animationPicker) {
    if (const auto [closed, confirmed] = m_animationPicker->draw(); closed) {
      if (confirmed && m_selectedSkill) {
        m_selectedSkill->setAnimationId(m_animationPicker->selection());
      }
      m_animationPicker.reset();
    }
  }

  if (ImGui::BeginChild("#orpg_skills_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_skills_editor_skills", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_skills->count());
      const auto [selected, maximum] = m_skillList.draw(ids, m_skills->count(), m_selectedSkill ? m_selectedSkill->id() : 0, [this](const int id) {
        const auto* skill = m_skills->skill(id);
        return std::format("{:04} {}", id, skill ? skill->name() : "");
      });
      if (selected) {
        selectSkill(m_skills->skill(*selected));
      }
      if (maximum) {
        const int id = m_selectedSkill ? m_selectedSkill->id() : 1;
        m_skills->resize(*maximum);
        // The selected skill may have been removed, the last one takes its place
        m_selectedSkill = nullptr;
        selectSkill(m_skills->skill(std::min(id, m_skills->count())));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_skills_editor_skills_skill_properties") && m_selectedSkill) {
      if (ImGui::BeginChild("##orpg_skills_skill_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        drawInvocation();
        drawMessage();
        drawRequiredWeapon();
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_skills_skill_panel_right")) {
        drawDamage();
        // The note gets a third of what's left, the effects the rest
        const float noteHeight = std::max(ImGui::GetDPIScaledValue(150.f), ImGui::GetContentRegionAvail().y / 3);
        m_effectsEditor.draw({-FLT_MIN, -(noteHeight + ImGui::GetStyle().ItemSpacing.y)});
        GroupBox noteGroup(trNOOP("Note"), "##orpg_skills_note_group", {-FLT_MIN, -FLT_MIN});
        if (noteGroup.begin()) {
          if (std::string note = m_selectedSkill->note(); ImGui::InputTextMultiline(std::format("##orpg_database_skills_note_{}", m_selectedSkill->id()).c_str(), &note, {-FLT_MIN, -FLT_MIN})) {
            m_selectedSkill->setNote(note);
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

void DBSkillsTab::selectSkill(Skill* skill) {
  if (skill == m_selectedSkill) {
    return;
  }
  m_selectedSkill = skill;
  m_effectsEditor.setEffects(skill ? &skill->effects() : nullptr);
  // The icon is composited again for the new skill
  m_iconButtonTexture.reset();
}

void DBSkillsTab::drawGeneralSettings() {
  if (!m_iconButtonTexture) {
    m_iconButtonTexture.emplace();
    m_iconButtonTexture->setSize(56, 56);
  }
  if (!m_iconButtonTexture->hasCompositeTextures()) {
    if (!m_itemSheet) {
      m_itemSheet.emplace("IconSheet");
    }
    const auto& [uv0, uv1] = m_itemSheet->rectForId(m_selectedSkill->iconIndex());
    const Point offset{static_cast<int>(uv0.x() * m_itemSheet->texture().width()), static_cast<int>(uv0.y() * m_itemSheet->texture().height())};
    m_iconButtonTexture->setTexturesToComposite({{m_itemSheet->texture(), {m_itemSheet->iconWidth(), m_itemSheet->iconHeight()}, offset}});
  }

  GroupBox group(trNOOP("General Settings"), "##orpg_skills_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_skills_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedSkill->name(); ImGui::InputText(std::format("##orpg_skills_editor_skills_skill_name_{}", m_selectedSkill->id()).c_str(), &name)) {
      m_selectedSkill->setName(name);
    }
    form.addRow(trNOOP("Icon"));
    ImGui::ImageButtonEx(ImGui::GetID("##orpg_database_items_image"), m_iconButtonTexture->get(), ImVec2(m_iconButtonTexture->size()), {0.f, 0.f}, {1.f, 1.f}, {}, {1.f, 1.f, 1.f, 1.f},
                         ImGuiButtonFlags_PressedOnDoubleClick);
    ImGui::SameLine();
    ImGui::Text("%d", m_selectedSkill->iconIndex());
    form.addRow(trNOOP("Description"));
    if (std::string description = m_selectedSkill->description(); ImGui::InputTextMultiline(std::format("##orpg_database_skills_description_{}", m_selectedSkill->id()).c_str(), &description,
                                                                                            {-FLT_MIN, ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 2})) {
      m_selectedSkill->setDescription(description);
    }
    form.addRow(trNOOP("Skill Type"));
    if (int stypeId = m_selectedSkill->stypeId();
        DBWidgets::TypeCombo(std::format("##orpg_database_skills_skilltype_{}", m_selectedSkill->id()).c_str(), Database::instance()->system->skillTypes(), stypeId)) {
      m_selectedSkill->setStypeId(stypeId);
    }
    form.addRow(trNOOP("MP Cost"));
    if (int mpCost = m_selectedSkill->mpCost(); ImGui::SpinInt(std::format("##orpg_database_skills_manacost_{}", m_selectedSkill->id()).c_str(), &mpCost)) {
      m_selectedSkill->setMpCost(std::clamp(mpCost, 0, 9999));
    }
    form.addRow(trNOOP("TP Cost"));
    if (int tpCost = m_selectedSkill->tpCost(); ImGui::SpinInt(std::format("##orpg_database_skills_tcost_{}", m_selectedSkill->id()).c_str(), &tpCost)) {
      m_selectedSkill->setTpCost(std::clamp(tpCost, 0, 999));
    }
    form.addRow(trNOOP("Scope"));
    if (Scope scope = m_selectedSkill->scope(); DBWidgets::EnumCombo(std::format("##orpg_database_skills_scopelist_{}", m_selectedSkill->id()).c_str(), scope)) {
      m_selectedSkill->setScope(scope);
    }
    form.addRow(trNOOP("Occasion"));
    if (Occasion occasion = m_selectedSkill->occasion(); DBWidgets::EnumCombo(std::format("##orpg_database_skills_occasionlist_{}", m_selectedSkill->id()).c_str(), occasion)) {
      m_selectedSkill->setOccasion(occasion);
    }
  }
  group.end();
}

void DBSkillsTab::drawInvocation() {
  GroupBox group(trNOOP("Invocation"), "##orpg_skills_invocation", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_skills_invocation_form");
    form.addRow(trNOOP("Speed"));
    if (int speed = m_selectedSkill->speed(); ImGui::SpinInt(std::format("##orpg_database_skills_speed_{}", m_selectedSkill->id()).c_str(), &speed)) {
      m_selectedSkill->setSpeed(std::clamp(speed, -2000, 2000));
    }
    form.addRow(trNOOP("Success"));
    if (int successRate = m_selectedSkill->successRate(); ImGui::SpinInt(std::format("##orpg_database_skills_successRate_{}", m_selectedSkill->id()).c_str(), &successRate, 1, 10, "%d%%")) {
      m_selectedSkill->setSuccessRate(std::clamp(successRate, 0, 100));
    }
    form.addRow(trNOOP("Repeat"));
    if (int repeats = m_selectedSkill->repeats(); ImGui::SpinInt("##orpg_database_skills_repeats", &repeats)) {
      m_selectedSkill->setRepeats(std::clamp(repeats, 1, 9));
    }
    form.addRow(trNOOP("TP Gain"));
    if (int tpGain = m_selectedSkill->tpGain(); ImGui::SpinInt(std::format("##orpg_database_skills_tpGain_{}", m_selectedSkill->id()).c_str(), &tpGain)) {
      m_selectedSkill->setTpGain(std::clamp(tpGain, 0, 100));
    }
    form.addRow(trNOOP("Hit Type"));
    if (HitType hitType = m_selectedSkill->hitType(); DBWidgets::EnumCombo(std::format("##orpg_database_skills_hitType_{}", m_selectedSkill->id()).c_str(), hitType)) {
      m_selectedSkill->setHitType(hitType);
    }
    form.addRow(trNOOP("Animation"));
    const int animationId = m_selectedSkill->animationId();
    const std::string animation = animationId == -1 ? trNOOP("Normal Attack") : animationId == 0 ? trNOOP("None") : Database::instance()->animationName(animationId);
    if (ImGui::Button(std::format("{}##orpg_database_skills_animation_{}", animation, m_selectedSkill->id()).c_str(), {-FLT_MIN, 0})) {
      m_animationPicker = AnimationPicker(Database::instance()->animations->animations(), animationId);
      m_animationPicker->setOpen(true);
    }
  }
  group.end();
}

void DBSkillsTab::drawMessage() {
  GroupBox group(trNOOP("Message"), "##orpg_skills_message", {-FLT_MIN, 0});
  if (group.begin()) {
    {
      // The user's name comes before the first line, which can be picked from the usual templates
      ImGui::HBoxLayout layout("##orpg_skills_message_layout", {ImGui::GetContentRegionAvail().x, 0});
      layout.addWidget();
      ImGui::TextDisabled("%s", trNOOP("(User Name)"));
      ImGui::SetNextItemWidth(layout.addWidget(3.f));
      if (std::string message1 = m_selectedSkill->message1(); ImGui::InputText(std::format("##orpg_database_message_message1_{}", m_selectedSkill->id()).c_str(), &message1)) {
        m_selectedSkill->setMessage1(message1);
      }
      ImGui::SetNextItemWidth(layout.addWidget(1.f));
      if (ImGui::BeginCombo(std::format("##orpg_database_message_templateList_{}", m_selectedSkill->id()).c_str(), "", ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft)) {
        for (const auto& message : m_messageTemplates) {
          if (ImGui::Selectable(message.c_str(), message == m_selectedSkill->message1())) {
            m_selectedSkill->setMessage1(message);
          }
        }
        ImGui::EndCombo();
      }
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (std::string message2 = m_selectedSkill->message2(); ImGui::InputText(std::format("##orpg_database_message_message2_{}", m_selectedSkill->id()).c_str(), &message2)) {
      m_selectedSkill->setMessage2(message2);
    }
  }
  group.end();
}

void DBSkillsTab::drawRequiredWeapon() {
  GroupBox group(trNOOP("Required Weapon"), "##orpg_skills_required_weapon", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_skills_required_weapon_form");
    const auto& weaponTypes = Database::instance()->system->weaponTypes();
    form.addRow(trNOOP("Weapon Type 1"));
    if (int wtypeId = m_selectedSkill->requiredWtypeId1(); DBWidgets::TypeCombo(std::format("##orpg_database_reqweapon_1_{}", m_selectedSkill->id()).c_str(), weaponTypes, wtypeId)) {
      m_selectedSkill->setRequiredWtypeId1(wtypeId);
    }
    form.addRow(trNOOP("Weapon Type 2"));
    if (int wtypeId = m_selectedSkill->requiredWtypeId2(); DBWidgets::TypeCombo(std::format("##orpg_database_reqweapon_2_{}", m_selectedSkill->id()).c_str(), weaponTypes, wtypeId)) {
      m_selectedSkill->setRequiredWtypeId2(wtypeId);
    }
  }
  group.end();
}

void DBSkillsTab::drawDamage() {
  GroupBox group(trNOOP("Damage"), "##orpg_skills_damage", {-FLT_MIN, 0});
  if (group.begin()) {
    auto& damage = m_selectedSkill->damage();
    ImGui::FormLayout form("##orpg_skills_damage_form");
    form.addRow(trNOOP("Type"));
    if (DamageType type = damage.type(); DBWidgets::EnumCombo(std::format("##orpg_database_skills_damage_type_{}", m_selectedSkill->id()).c_str(), type)) {
      damage.setType(type);
    }
    form.addRow(trNOOP("Element"));
    // -1 uses the element of the attacker's weapon
    const auto elementName = [](const int id) -> std::string { return id == -1 ? trNOOP("Normal Attack") : id == 0 ? trNOOP("None") : Database::instance()->elementNameOrId(id); };
    if (ImGui::BeginCombo(std::format("##orpg_database_skills_damage_element_{}", m_selectedSkill->id()).c_str(), elementName(damage.elementId()).c_str())) {
      const int count = static_cast<int>(Database::instance()->system->elements().size());
      for (int id = -1; id < count; ++id) {
        const bool selected = damage.elementId() == id;
        if (ImGui::Selectable(std::format("{}##{}", elementName(id), id).c_str(), selected)) {
          damage.setElementId(id);
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    form.addRow(trNOOP("Formula"));
    if (std::string formula = damage.formula(); ImGui::InputText("##orpg_database_skills_formula", &formula)) {
      damage.setFormula(formula);
    }
    form.addRow(trNOOP("Variance"));
    if (int variance = damage.variance(); ImGui::SpinInt(std::format("##orpg_database_skills_variance_{}", m_selectedSkill->id()).c_str(), &variance, 1, 10, "%d%%")) {
      damage.setVariance(std::clamp(variance, 0, 100));
    }
    form.addRow(trNOOP("Critical Hits"));
    if (bool critical = damage.critical(); ImGui::Checkbox("##orpg_database_skills_crits", &critical)) {
      damage.setCritical(critical);
    }
  }
  group.end();
}

std::optional<UndoRecord> DBSkillsTab::undoRecord() const {
  if (!m_selectedSkill) {
    return std::nullopt;
  }
  const int id = m_selectedSkill->id();
  return UndoRecord::make<Skill>(std::format("skill:{}", id), trFormat("Skill {:04}", id), [id] { return Database::instance()->skills->skill(id); });
}
