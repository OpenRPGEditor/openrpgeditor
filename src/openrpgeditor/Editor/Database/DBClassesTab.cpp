#include "Editor/Database/DBClassesTab.hpp"

#include "Editor/App/Application.hpp"

#include "Database/Class.hpp"
#include "Database/RPGEquations.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui_internal.h"
#include "implot.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

void DBClassesTab::drawExperienceGraph(const ExperienceGraphMode mode) {
  if (!m_selectedClass) {
    return;
  }

  std::array<uint32_t, 99> levels;
  std::array<uint32_t, 99> totalExp;
  std::array<uint32_t, 99> nextExp;
  for (int i = 0; i < 99; ++i) {
    const int level = i + 1;
    levels[i] = level;
    totalExp[i] = rpg::equations::experienceForLevel(level, m_expWorkValues[0], m_expWorkValues[1], m_expWorkValues[2], m_expWorkValues[3]);
    if (level < 99) {
      nextExp[i] = rpg::equations::experienceForLevel(level + 1, m_expWorkValues[0], m_expWorkValues[1], m_expWorkValues[2], m_expWorkValues[3]) - totalExp[i];
    }
  }

  // The levels in five columns of twenty, with the curve and the parameters in a column beside them, so the dialog is
  // no taller than the table. The last level has no next level to reach.
  const auto& values = mode == ExperienceGraphMode::Total ? totalExp : nextExp;
  const int count = mode == ExperienceGraphMode::Total ? 99 : 98;
  constexpr int rows = 20;
  constexpr int columns = 5;

  ImGui::HBoxLayout layout("##exp_layout", {ImGui::GetContentRegionAvail().x, 0}, 0.f);
  layout.addWidget();
  ImGui::PushFont(App::APP->getMonoFont());
  // Rows packed as tightly as lines of text, to keep the dialog short
  ImGui::PushStyleVarY(ImGuiStyleVar_CellPadding, 0.f);
  const float tableHeight = ImGui::GetTextLineHeight() * rows;
  // As wide as its columns rather than the dialog
  if (ImGui::BeginTable("##exp_table", columns * 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
    for (int row = 0; row < rows; ++row) {
      ImGui::TableNextRow();
      for (int column = 0; column < columns; ++column) {
        const int index = column * rows + row;
        ImGui::TableNextColumn();
        if (index < count) {
          ImGui::TextDisabled("L%2d", levels[index]);
        }
        ImGui::TableNextColumn();
        if (index < count) {
          const std::string text = std::format("{:>7}", values[index]);
          ImGui::TextUnformatted(text.c_str());
        }
      }
    }
    ImGui::EndTable();
  }
  ImGui::PopStyleVar();
  ImGui::PopFont();

  const float columnWidth = layout.addWidget(1.f);
  ImGui::VBoxLayout column("##exp_right_column", {columnWidth > 0.f ? columnWidth : ImGui::GetDPIScaledValue(400.f), tableHeight}, 0.f);
  // The curve takes what the parameters don't need
  const float plotHeight = column.addWidget(1.f);
  if (ImPlot::BeginPlot("EXP Curve", {-FLT_MIN, plotHeight > 0.f ? plotHeight : ImGui::GetDPIScaledValue(150.f)}, ImPlotFlags_CanvasOnly)) {
    ImPlot::SetupAxis(ImAxis_X1, nullptr, ImPlotAxisFlags_NoDecorations | ImPlotAxisFlags_AutoFit);
    ImPlot::SetupAxis(ImAxis_Y1, nullptr, ImPlotAxisFlags_NoDecorations | ImPlotAxisFlags_AutoFit);
    ImPlot::PlotShaded(mode == ExperienceGraphMode::Next ? "##Next" : "##Total", levels.data(), values.data(), count);
    ImPlot::EndPlot();
  }

  column.addWidget();
  GroupBox group(trNOOP("Parameters"), "##exp_parameters", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##exp_parameters_form");
    form.addRow(trNOOP("Base Value"));
    ImGui::SliderInt("##exp_base_value_drag", &m_expWorkValues[0], 10, 50);
    form.addRow(trNOOP("Extra Value"));
    ImGui::SliderInt("##exp_extra_value_drag", &m_expWorkValues[1], 0, 40);
    form.addRow(trNOOP("Acceleration A"));
    ImGui::SliderInt("##exp_accel_a_value_drag", &m_expWorkValues[2], 10, 50);
    form.addRow(trNOOP("Acceleration B"));
    ImGui::SliderInt("##exp_accel_b_value_drag", &m_expWorkValues[3], 10, 50);
  }
  group.end();
}

void DBClassesTab::drawExpDialog() {
  if (!m_expDialogOpen) {
    return;
  }

  if (m_expDialog.begin(trNOOP("EXP Curve"), m_expDialogOpen)) {
    if (ImGui::BeginTabBar("##exp_graph_tabbar")) {
      if (ImGui::BeginTabItem(trNOOP("To Next Level"))) {
        drawExperienceGraph(ExperienceGraphMode::Next);
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem(trNOOP("Total"))) {
        drawExperienceGraph(ExperienceGraphMode::Total);
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }

    if (const auto button = m_expDialog.end(); button == ModalDialog::Button::Ok) {
      m_selectedClass->setExpParams(m_expWorkValues);
      m_expDialogOpen = false;
    } else if (button == ModalDialog::Button::Cancel) {
      m_expDialogOpen = false;
    }
  }
}

void DBClassesTab::draw() {
  if (!m_classes) {
    return;
  }

  // The dialog comes first so what it changes shows up in the same frame
  if (m_selectedClass) {
    drawExpDialog();
  }

  if (ImGui::BeginChild("#orpg_classes_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_classes_editor_classes", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_classes->count());
      const auto [selected, maximum] = m_classList.draw(ids, m_classes->count(), m_selectedClass ? m_selectedClass->id() : 0, [](const int id) { return Database::instance()->classNameAndId(id); });
      if (selected) {
        selectClass(m_classes->classType(*selected));
      }
      if (maximum) {
        const int id = m_selectedClass ? m_selectedClass->id() : 1;
        m_classes->resize(*maximum);
        // The selected class may have been removed, the last one takes its place
        m_selectedClass = nullptr;
        selectClass(m_classes->classType(std::min(id, m_classes->count())));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_classes_editor_classes_class_properties") && m_selectedClass) {
      if (ImGui::BeginChild("##orpg_classes_class_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        drawParameterCurves();
        drawSkillsToLearn();
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_classes_class_panel_right")) {
        // The note gets a third of the column, the traits the rest
        const float noteHeight = std::max(ImGui::GetDPIScaledValue(150.f), ImGui::GetContentRegionAvail().y / 3);
        m_traitsEditor.draw({-FLT_MIN, ImGui::GetContentRegionAvail().y - noteHeight - ImGui::GetStyle().ItemSpacing.y});
        GroupBox noteGroup(trNOOP("Note"), "##orpg_classes_note_group", {-FLT_MIN, -FLT_MIN});
        if (noteGroup.begin()) {
          if (std::string note = m_selectedClass->note(); ImGui::InputTextMultiline("##orpg_classes_note", &note, {-FLT_MIN, -FLT_MIN})) {
            m_selectedClass->setNote(note);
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

void DBClassesTab::selectClass(Class* class_) {
  if (class_ == m_selectedClass) {
    return;
  }
  m_selectedClass = class_;
  m_traitsEditor.setTraits(class_ ? &class_->traits() : nullptr);
}

void DBClassesTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_classes_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_classes_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedClass->name(); ImGui::InputText("##orpg_classes_editor_actors_actor_name", &name)) {
      m_selectedClass->setName(name);
    }
    form.addRow(trNOOP("EXP Curve"));
    const auto& params = m_selectedClass->expParams();
    if (ImGui::Button(std::format("[{}, {}, {}, {}]##exp_curve_button", params[0], params[1], params[2], params[3]).c_str(), {-FLT_MIN, 0})) {
      m_expWorkValues = params;
      m_expDialogOpen = true;
    }
  }
  group.end();
}

void DBClassesTab::drawParameterCurves() {
  struct Curve {
    const char* name;
    ImVec4 color;
    float maximum;
  };
  const std::array<Curve, 8> curves{{
      {trNOOP("Max HP"), {.81f, .5f, .37f, 1.f}, 9999.f},
      {trNOOP("Max MP"), {.31f, .5f, .87f, 1.f}, 9999.f},
      {trNOOP("Attack"), {.75f, .25f, .37f, 1.f}, 999.f},
      {trNOOP("Defense"), {.56f, .69f, .37f, 1.f}, 999.f},
      {trNOOP("M.Attack"), {.75f, .31f, .69f, 1.f}, 999.f},
      {trNOOP("M.Defense"), {.25f, .62f, .25f, 1.f}, 999.f},
      {trNOOP("Agility"), {.31f, .69f, .87f, 1.f}, 999.f},
      {trNOOP("Luck"), {.81f, .69f, .25f, 1.f}, 999.f},
  }};

  GroupBox group(trNOOP("Parameter Curves"), "##orpg_classes_class_parameter_curves", {-FLT_MIN, 0});
  if (group.begin()) {
    // Two rows of four like the MV editor, sharing the group's width. When the group is too narrow for four to be
    // readable they go two to a row instead.
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float available = ImGui::GetContentRegionAvail().x;
    const int columns = (available - spacing * 3) / 4 >= ImGui::GetDPIScaledValue(64.f) ? 4 : 2;
    const float side = std::clamp(std::floor((available - spacing * static_cast<float>(columns - 1)) / static_cast<float>(columns)), 1.f, ImGui::GetDPIScaledValue(160.f));
    for (int i = 0; const auto& [name, color, maximum] : curves) {
      if (i % columns != 0) {
        ImGui::SameLine();
      }
      if (ImPlot::BeginPlot(name, {side, side}, ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoBoxSelect | ImPlotFlags_NoMouseText)) {
        ImPlotSpec spec;
        spec.MarkerFillColor = color;
        ImPlot::SetupAxis(ImAxis_X1, nullptr, ImPlotAxisFlags_NoDecorations | ImPlotAxisFlags_AutoFit);
        ImPlot::SetupAxis(ImAxis_Y1, nullptr, ImPlotAxisFlags_NoDecorations);
        ImPlot::SetupAxesLimits(0.f, 99.f, 0.f, maximum, ImPlotCond_Always);
        const auto& values = m_selectedClass->params()[i];
        ImPlot::PlotShaded(std::format("##{}", name).c_str(), values.data(), values.size(), 0, 1, 0, spec);
        ImPlot::EndPlot();
      }
      ++i;
    }
  }
  group.end();
}

void DBClassesTab::drawSkillsToLearn() {
  // Fills the rest of the column, but keeps a few rows visible when the column is short
  const float height = std::max(ImGui::GetContentRegionAvail().y, ImGui::GetDPIScaledValue(150.f));
  GroupBox group(trNOOP("Skills to Learn"), "##orpg_classes_skills_to_learn", {-FLT_MIN, height});
  if (group.begin() &&
      ImGui::BeginTable("##orpg_class_skills_list", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY, {-FLT_MIN, -FLT_MIN})) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(trNOOP("Level"));
    ImGui::TableSetupColumn(trNOOP("Skill"));
    ImGui::TableSetupColumn(trNOOP("Note"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();

    for (int i = 0; const auto& learning : m_selectedClass->learnings()) {
      const auto skill = Database::instance()->skills->skill(learning.skillId());
      if (!skill) {
        continue;
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Selectable(std::format("Lv {:3}##{}", learning.level(), i).c_str(), false, ImGuiSelectableFlags_SpanAllColumns);
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(skill->name().c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(learning.note().c_str());
      ++i;
    }
    ImGui::EndTable();
  }
  group.end();
}

std::optional<UndoRecord> DBClassesTab::undoRecord() const {
  if (!m_selectedClass) {
    return std::nullopt;
  }
  const int id = m_selectedClass->id();
  return UndoRecord::make<Class>(std::format("class:{}", id), trFormat("Class {:04}", id), [id] { return Database::instance()->classes->classType(id); });
}
