#pragma once

#include "Database/Damage.hpp"
#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/IconSheet.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"

#include <imgui.h>
#include <magic_enum/magic_enum.hpp>
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <array>
#include <optional>

#include <format>
#include <string>
#include <vector>

/**
 * Widgets the database tabs share, so every type list, Note box and the like works the same way.
 */
namespace DBWidgets {

/**
 * How much smaller than its minimum size the database editor's current tab is, set by the editor each frame for
 * BeginPropertiesPanel().
 */
inline ImVec2 TabShortfall{0.f, 0.f};

/**
 * Begins a record tab's properties panel, beside its list: the panel fills the rest of the tab and scrolls when the tab
 * is smaller than its minimum size, while the list stays put. The properties should only be drawn when this returns
 * true, and EndPropertiesPanel() always follows.
 */
inline bool BeginPropertiesPanel(const char* id) {
  ImGui::PushID(id);
  const bool open = ImGui::BeginChild("##properties_panel", {0.f, 0.f}, 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_HorizontalScrollbar);
  // The contents are what the panel would have had at the tab's minimum size, and don't scroll themselves, so the wheel
  // scrolls the panel unless it's over a list that scrolls
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const ImVec2 size{avail.x + TabShortfall.x, avail.y + TabShortfall.y};
  return ImGui::BeginChild("##properties_contents", size, 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) && open;
}

inline void EndPropertiesPanel() {
  ImGui::EndChild();
  ImGui::EndChild();
  ImGui::PopID();
}

/**
 * How much height what goes above a tab's Note box gets: the note takes a third of what's left, and at least 150.
 */
inline float SpaceAboveNote() {
  const float noteHeight = std::max(ImGui::GetScaledValue(150.f), ImGui::GetContentRegionAvail().y / 3);
  return ImGui::GetContentRegionAvail().y - noteHeight - ImGui::GetStyle().ItemSpacing.y;
}

/**
 * A record's name, in a text field as wide as it's given.
 */
template <typename Record>
void NameField(Record& record) {
  if (std::string name = record.name(); ImGui::InputText(std::format("##record_name_{}", record.id()).c_str(), &name)) {
    record.setName(name);
  }
}

/**
 * A record's description: two lines, as the game's help window shows it.
 */
template <typename Record>
void DescriptionField(Record& record) {
  if (std::string description = record.description();
      ImGui::InputTextMultiline(std::format("##record_description_{}", record.id()).c_str(), &description, {-FLT_MIN, ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 2})) {
    record.setDescription(description);
  }
}

/**
 * A record's Note, filling the rest of the space. The text box's ID is the record's, so switching records while
 * editing a note doesn't carry the text over.
 */
template <typename Record>
void NoteGroup(Record& record) {
  GroupBox group(trNOOP("Note"), "##record_note_group", {-FLT_MIN, -FLT_MIN});
  if (group.begin()) {
    if (std::string note = record.note(); ImGui::InputTextMultiline(std::format("##record_note_{}", record.id()).c_str(), &note, {-FLT_MIN, -FLT_MIN})) {
      record.setNote(note);
    }
  }
  group.end();
}

/**
 * Picks an index into @p names, one of the type lists in System. Index 0 is shown as None, like the MV editor does.
 */
inline bool TypeCombo(const char* id, const std::vector<std::string>& names, int& value) {
  const auto nameOf = [&](const int index) -> std::string {
    if (index <= 0 || index >= static_cast<int>(names.size())) {
      return trNOOP("None");
    }
    return names[index];
  };

  bool changed = false;
  if (ImGui::BeginCombo(id, nameOf(value).c_str())) {
    for (int index = 0; index < static_cast<int>(names.size()); ++index) {
      const bool selected = value == index;
      if (ImGui::Selectable(std::format("{}##{}", nameOf(index), index).c_str(), selected) && !selected) {
        value = index;
        changed = true;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  return changed;
}

/**
 * The Damage group of skills and items: type, element, formula, variance and critical hits.
 */
inline void DamageGroup(Damage& damage) {
  GroupBox group(trNOOP("Damage"), "##db_damage_group", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##db_damage_form");
    form.addRow(trNOOP("Type"));
    if (DamageType type = damage.type(); ImGui::EnumCombo("##db_damage_type", type)) {
      damage.setType(type);
    }
    form.addRow(trNOOP("Element"));
    // -1 uses the element of the attacker's weapon
    const auto elementName = [](const int id) -> std::string { return id == -1 ? trNOOP("Normal Attack") : id == 0 ? trNOOP("None") : Database::instance()->elementNameOrId(id); };
    if (ImGui::BeginCombo("##db_damage_element", elementName(damage.elementId()).c_str())) {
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
    if (std::string formula = damage.formula(); ImGui::InputText("##db_damage_formula", &formula)) {
      damage.setFormula(formula);
    }
    form.addRow(trNOOP("Variance"));
    if (int variance = damage.variance(); ImGui::SpinInt("##db_damage_variance", &variance, 1, 10, "%d%%")) {
      damage.setVariance(std::clamp(variance, 0, 100));
    }
    form.addRow(trNOOP("Critical Hits"));
    if (bool critical = damage.critical(); ImGui::Checkbox("##db_damage_critical", &critical)) {
      damage.setCritical(critical);
    }
  }
  group.end();
}

/**
 * The Invocation group of skills and items: speed, success, repeats, TP gain, hit type and animation. The animation
 * button opens @p animationPicker, which the tab draws and applies.
 */
template <typename Usable>
void InvocationGroup(Usable& usable, std::optional<AnimationPicker>& animationPicker) {
  GroupBox group(trNOOP("Invocation"), "##db_invocation_group", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##db_invocation_form");
    form.addRow(trNOOP("Speed"));
    if (int speed = usable.speed(); ImGui::SpinInt("##db_invocation_speed", &speed)) {
      usable.setSpeed(std::clamp(speed, -2000, 2000));
    }
    form.addRow(trNOOP("Success"));
    if (int successRate = usable.successRate(); ImGui::SpinInt("##db_invocation_success_rate", &successRate, 1, 10, "%d%%")) {
      usable.setSuccessRate(std::clamp(successRate, 0, 100));
    }
    form.addRow(trNOOP("Repeat"));
    if (int repeats = usable.repeats(); ImGui::SpinInt("##db_invocation_repeats", &repeats)) {
      usable.setRepeats(std::clamp(repeats, 1, 9));
    }
    form.addRow(trNOOP("TP Gain"));
    if (int tpGain = usable.tpGain(); ImGui::SpinInt("##db_invocation_tp_gain", &tpGain)) {
      usable.setTpGain(std::clamp(tpGain, 0, 100));
    }
    form.addRow(trNOOP("Hit Type"));
    if (auto hitType = usable.hitType(); ImGui::EnumCombo("##db_invocation_hit_type", hitType)) {
      usable.setHitType(hitType);
    }
    form.addRow(trNOOP("Animation"));
    const int animationId = usable.animationId();
    const std::string animation = animationId == -1 ? trNOOP("Normal Attack") : animationId == 0 ? trNOOP("None") : Database::instance()->animationName(animationId);
    if (ImGui::Button(std::format("{}##db_invocation_animation", animation).c_str(), {-FLT_MIN, 0})) {
      animationPicker = AnimationPicker(Database::instance()->animations->animations(), animationId);
      animationPicker->setOpen(true);
    }
  }
  group.end();
}

/**
 * A record's icon and its index, for the Icon row of a form. @p texture is composited from the icon sheet when it's
 * empty, so reset it when the icon or the record changes.
 */
inline void IconField(const char* id, std::optional<CheckeredCompositeTexture>& texture, std::optional<IconSheet>& sheet, const int iconIndex, const int size) {
  if (!sheet) {
    sheet.emplace("IconSheet");
  }
  if (!texture) {
    texture.emplace();
    texture->setSize(size, size);
  }
  if (!texture->hasCompositeTextures()) {
    const auto& [uv0, uv1] = sheet->rectForId(iconIndex);
    const Point offset{static_cast<int>(uv0.x() * sheet->texture().width()), static_cast<int>(uv0.y() * sheet->texture().height())};
    texture->setTexturesToComposite({{sheet->texture(), {sheet->iconWidth(), sheet->iconHeight()}, offset}});
  }
  ImGui::ImageButtonEx(ImGui::GetID(id), texture->get(), ImVec2(texture->size()), {0.f, 0.f}, {1.f, 1.f}, {}, {1.f, 1.f, 1.f, 1.f}, ImGuiButtonFlags_PressedOnDoubleClick);
  ImGui::SameLine();
  ImGui::Text("%d", iconIndex);
}

/**
 * The Parameter Changes group of weapons and armors, in two columns in the order the MV editor shows them.
 */
template <typename Equipment>
void ParameterChangesGroup(Equipment& equipment) {
  struct Parameter {
    const char* name;
    int index;
    int limit;
  };
  // The indices are those of params: Max HP, Max MP, Attack, Defense, M.Attack, M.Defense, Agility, Luck
  const std::array<Parameter, 8> parameters{{
      {trNOOP("Attack"), 2, 999},
      {trNOOP("Defense"), 3, 999},
      {trNOOP("M.Attack"), 4, 999},
      {trNOOP("M.Defense"), 5, 999},
      {trNOOP("Agility"), 6, 999},
      {trNOOP("Luck"), 7, 999},
      {trNOOP("Max HP"), 0, 9999},
      {trNOOP("Max MP"), 1, 9999},
  }};

  GroupBox group(trNOOP("Parameter Changes"), "##db_parameter_changes_group", {-FLT_MIN, 0});
  if (group.begin() && ImGui::BeginTable("##db_parameter_changes", 4, ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn("##label1", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##value1", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##label2", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##value2", ImGuiTableColumnFlags_WidthStretch);
    for (const auto& [name, index, limit] : parameters) {
      ImGui::TableNextColumn();
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(name);
      ImGui::TableNextColumn();
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (int value = equipment.param(index); ImGui::SpinInt(std::format("##db_parameter_{}", index).c_str(), &value)) {
        equipment.setParam(index, std::clamp(value, -limit, limit));
      }
    }
    ImGui::EndTable();
  }
  group.end();
}

} // namespace DBWidgets
