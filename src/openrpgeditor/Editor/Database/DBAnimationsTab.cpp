#include "Editor/Database/DBAnimationsTab.hpp"

#include "Database/Animations.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

namespace {
// Animation sheets are laid out in cells this many pixels square, five to a row, like rpg_sprites.js expects
constexpr int CellSize = 192;
constexpr int CellsPerRow = 5;
// The MV runtime shows a new frame every four game frames
constexpr float SecondsPerFrame = 4.f / 60.f;
// The preview is scaled down from the size of the game screen
constexpr ImVec2 ScreenSize{816.f, 624.f};

std::string flashText(const Animation::Timing& timing) {
  if (timing.flashScope() == FlashScope::None) {
    return {};
  }
  if (timing.flashScope() == FlashScope::Hide_Target) {
    return trFormat("{}, {} frames", DecodeEnumName(timing.flashScope()), timing.flashDuration());
  }
  const auto& color = timing.flashColor();
  return trFormat("{}({},{},{},{}), {} frames", DecodeEnumName(timing.flashScope()), color.r(), color.g(), color.b(), color.intensity(), timing.flashDuration());
}
} // namespace

void DBAnimationsTab::draw() {
  if (!m_animations) {
    return;
  }

  // The picker and dialog come first so what they change shows up in the same frame
  if (!m_imagePicker) {
    m_imagePicker.emplace(ImagePicker::PickerMode::Animation, "", "");
  }
  if (const auto [closed, confirmed] = m_imagePicker->draw(); closed) {
    if (confirmed && m_selectedAnimation) {
      m_imagePicker->accept();
      if (m_pickerSelection == 0) {
        m_selectedAnimation->setAnimation1Name(m_imagePicker->selectedImage());
      } else {
        m_selectedAnimation->setAnimation2Name(m_imagePicker->selectedImage());
      }
    }
  }
  if (m_selectedAnimation) {
    drawTimingDialog();
  }

  if (ImGui::BeginChild("#orpg_animations_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_animations_editor_animations", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_animations->count());
      const auto [selected, maximum] =
          m_animationList.draw(ids, m_animations->count(), m_selectedAnimation ? m_selectedAnimation->id() : 0, [](const int id) { return Database::instance()->animationNameAndId(id); });
      if (selected) {
        selectAnimation(m_animations->animation(*selected));
      }
      if (maximum) {
        const int id = m_selectedAnimation ? m_selectedAnimation->id() : 1;
        m_animations->resize(*maximum);
        // The selected animation may have been removed, the last one takes its place
        m_selectedAnimation = nullptr;
        selectAnimation(m_animations->animation(std::min(id, m_animations->count())));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_animations_editor_animations_animation_properties") && m_selectedAnimation) {
      updatePlayback();
      drawGeneralSettings();
      // The preview gets what the timings don't need
      const float timingsHeight = std::max(ImGui::GetDPIScaledValue(200.f), ImGui::GetContentRegionAvail().y / 3);
      drawPreview(ImGui::GetContentRegionAvail().y - timingsHeight - ImGui::GetStyle().ItemSpacing.y);
      drawTimings(timingsHeight);
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBAnimationsTab::selectAnimation(Animation* animation) {
  if (animation == m_selectedAnimation) {
    return;
  }
  m_selectedAnimation = animation;
  m_frame = 0;
  m_selectedTiming = -1;
  stop();
}

int DBAnimationsTab::frameCount() const { return m_selectedAnimation ? static_cast<int>(m_selectedAnimation->frames().size()) : 0; }

void DBAnimationsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_animations_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_animations_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedAnimation->name(); ImGui::InputText("##orpg_animations_editor_name", &name)) {
      m_selectedAnimation->setName(name);
    }
    form.addRow(trNOOP("Images"));
    {
      ImGui::HBoxLayout layout("##orpg_animations_images_layout", {ImGui::GetContentRegionAvail().x, 0});
      if (ImGui::Button(std::format("{}##orpg_animations_name1_selection", m_selectedAnimation->animation1Name()).c_str(), {layout.addWidget(1.f), 0})) {
        m_pickerSelection = 0;
        m_imagePicker->setImageInfo(m_selectedAnimation->animation1Name(), "");
        m_imagePicker->setOpen(true);
      }
      if (ImGui::Button(std::format("{}##orpg_animations_name2_selection", m_selectedAnimation->animation2Name()).c_str(), {layout.addWidget(1.f), 0})) {
        m_pickerSelection = 1;
        m_imagePicker->setImageInfo(m_selectedAnimation->animation2Name(), "");
        m_imagePicker->setOpen(true);
      }
    }
    form.addRow(trNOOP("Position"));
    if (Position position = m_selectedAnimation->position(); DBWidgets::EnumCombo("##orpg_animations_position", position)) {
      m_selectedAnimation->setPosition(position);
    }
  }
  group.end();
}

void DBAnimationsTab::drawPreview(const float height) {
  GroupBox group(trNOOP("Preview"), "##orpg_animations_preview", {-FLT_MIN, std::max(height, ImGui::GetDPIScaledValue(150.f))});
  if (!group.begin()) {
    group.end();
    return;
  }

  const int frames = frameCount();
  {
    // Stepping through the frames, and playing them with their sounds and flashes
    ImGui::HBoxLayout layout("##orpg_animations_frame_layout", {ImGui::GetContentRegionAvail().x, 0});
    layout.addWidget();
    ImGui::BeginDisabled(frames == 0);
    if (ImGui::Button(m_playing ? trNOOP("Stop") : trNOOP("Play"))) {
      if (m_playing) {
        stop();
      } else {
        play();
      }
    }
    layout.addWidget();
    if (ImGui::ArrowButton("##orpg_animations_previous_frame", ImGuiDir_Left)) {
      stop();
      m_frame = std::max(0, m_frame - 1);
    }
    ImGui::SetNextItemWidth(layout.addWidget(1.f));
    if (int frame = m_frame + 1; ImGui::SliderInt("##orpg_animations_frames_slider", &frame, 1, std::max(1, frames), trNOOP("Frame %d"))) {
      stop();
      m_frame = std::clamp(frame - 1, 0, std::max(0, frames - 1));
    }
    layout.addWidget();
    if (ImGui::ArrowButton("##orpg_animations_next_frame", ImGuiDir_Right)) {
      stop();
      m_frame = std::min(std::max(0, frames - 1), m_frame + 1);
    }
    ImGui::EndDisabled();
  }

  const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
  const ImVec2 canvasSize = ImGui::GetContentRegionAvail();
  ImGui::InvisibleButton("##orpg_animations_canvas", ImMax(canvasSize, ImVec2{1.f, 1.f}));
  if (canvasSize.x > 1.f && canvasSize.y > 1.f) {
    drawFrame(canvasMin, canvasSize);
  }
  group.end();
}

void DBAnimationsTab::loadSheets() {
  const std::array names{std::string{m_selectedAnimation->animation1Name()}, std::string{m_selectedAnimation->animation2Name()}};
  for (int i = 0; i < 2; ++i) {
    if (m_sheetNames[i] == names[i]) {
      continue;
    }
    m_sheetNames[i] = names[i];
    m_sheets[i] = names[i].empty() ? Texture{} : ResourceManager::instance()->loadAnimationImage(names[i]);
  }
}

void DBAnimationsTab::drawFrame(const ImVec2& canvasMin, const ImVec2& canvasSize) {
  loadSheets();

  ImDrawList* drawList = ImGui::GetWindowDrawList();
  const ImVec2 canvasMax = canvasMin + canvasSize;
  drawList->PushClipRect(canvasMin, canvasMax, true);
  drawList->AddRectFilled(canvasMin, canvasMax, IM_COL32(24, 24, 32, 255));

  // The game screen scaled to fit, with the target in the lower middle like the MV editor's preview
  const float scale = std::min(canvasSize.x / ScreenSize.x, canvasSize.y / ScreenSize.y);
  const ImVec2 center = canvasMin + canvasSize * 0.5f;
  const ImVec2 targetSize = ImVec2{144.f, 144.f} * scale;
  const ImVec2 targetMin{center.x - targetSize.x / 2, center.y - targetSize.y / 4};
  const ImVec2 targetMax = targetMin + targetSize;
  if (!m_hideTarget) {
    ImU32 targetColor = IM_COL32(110, 110, 130, 255);
    if (m_targetFlash) {
      // The target takes on the flash color, fading over its duration
      const auto& [color, remaining, duration] = *m_targetFlash;
      const float t = remaining / duration * static_cast<float>(color[3]) / 255.f;
      targetColor = ImGui::GetColorU32(ImLerp(ImGui::ColorConvertU32ToFloat4(targetColor), ImVec4{color[0] / 255.f, color[1] / 255.f, color[2] / 255.f, 1.f}, t));
    }
    drawList->AddRectFilled(targetMin, targetMax, targetColor, 4.f * scale);
  }

  // Where the cells are placed from, by the animation's position
  ImVec2 origin;
  switch (m_selectedAnimation->position()) {
  case Position::Head:
    origin = {center.x, targetMin.y};
    break;
  case Position::Center:
    origin = (targetMin + targetMax) * 0.5f;
    break;
  case Position::Feet:
    origin = {center.x, targetMax.y};
    break;
  case Position::Screen:
    origin = center;
    break;
  }

  if (m_frame >= 0 && m_frame < frameCount()) {
    for (const auto& part : m_selectedAnimation->frames()[m_frame]) {
      const int pattern = part.pattern();
      if (pattern < 0) {
        continue;
      }
      // Patterns from 100 on are cells of the second image
      const Texture& sheet = m_sheets[pattern < 100 ? 0 : 1];
      if (!sheet) {
        continue;
      }
      const int cell = pattern % 100;
      const ImVec2 uvMin{static_cast<float>(cell % CellsPerRow * CellSize) / sheet.width(), static_cast<float>(cell / CellsPerRow * CellSize) / sheet.height()};
      const ImVec2 uvMax = uvMin + ImVec2{static_cast<float>(CellSize) / sheet.width(), static_cast<float>(CellSize) / sheet.height()};

      // Each cell is scaled and rotated about its center, and mirrored horizontally
      const float half = CellSize * part.scale() / 100.f * scale / 2;
      const float angle = static_cast<float>(part.rotation()) * std::numbers::pi_v<float> / 180.f;
      const float cosA = std::cos(angle);
      const float sinA = std::sin(angle);
      const ImVec2 cellCenter = origin + ImVec2{static_cast<float>(part.x()), static_cast<float>(part.y())} * scale;
      const auto corner = [&](const float x, const float y) { return cellCenter + ImVec2{x * cosA - y * sinA, x * sinA + y * cosA}; };
      const bool mirrored = part.mirror() == Mirror::Yes;
      const float uLeft = mirrored ? uvMax.x : uvMin.x;
      const float uRight = mirrored ? uvMin.x : uvMax.x;
      drawList->AddImageQuad(sheet, corner(-half, -half), corner(half, -half), corner(half, half), corner(-half, half), {uLeft, uvMin.y}, {uRight, uvMin.y}, {uRight, uvMax.y}, {uLeft, uvMax.y},
                             IM_COL32(255, 255, 255, std::clamp(part.opacity(), 0, 255)));
    }
  }

  if (m_screenFlash) {
    const auto& [color, remaining, duration] = *m_screenFlash;
    const int alpha = static_cast<int>(static_cast<float>(color[3]) * remaining / duration);
    drawList->AddRectFilled(canvasMin, canvasMax, IM_COL32(color[0], color[1], color[2], std::clamp(alpha, 0, 255)));
  }
  drawList->PopClipRect();
}

void DBAnimationsTab::play() {
  m_playing = true;
  m_frame = 0;
  m_frameTime = 0.f;
  m_screenFlash.reset();
  m_targetFlash.reset();
  m_hideTarget = false;
  startTimings(m_frame);
}

void DBAnimationsTab::stop() {
  m_playing = false;
  m_screenFlash.reset();
  m_targetFlash.reset();
  m_hideTarget = false;
  m_hideTargetRemaining = 0.f;
}

void DBAnimationsTab::updatePlayback() {
  const float delta = ImGui::GetIO().DeltaTime;
  // Flashes count down in game frames
  const auto fade = [&](std::optional<Flash>& flash) {
    if (flash && (flash->remaining -= delta * 60.f) <= 0.f) {
      flash.reset();
    }
  };
  fade(m_screenFlash);
  fade(m_targetFlash);
  if (m_hideTarget && (m_hideTargetRemaining -= delta * 60.f) <= 0.f) {
    m_hideTarget = false;
  }

  if (!m_playing) {
    return;
  }
  m_frameTime += delta;
  while (m_frameTime >= SecondsPerFrame) {
    m_frameTime -= SecondsPerFrame;
    if (m_frame + 1 >= frameCount()) {
      m_playing = false;
      return;
    }
    ++m_frame;
    startTimings(m_frame);
  }
}

void DBAnimationsTab::startTimings(const int frame) {
  for (const auto& timing : m_selectedAnimation->timings()) {
    if (timing.frame() != frame) {
      continue;
    }
    if (const Audio* se = timing.se(); se && !se->name().empty()) {
      // The oldest sound makes way once a few are playing
      if (m_sounds.size() >= 8) {
        m_sounds.erase(m_sounds.begin());
      }
      auto& sound = m_sounds.emplace_back(ResourceManager::instance()->loadSE(se->name()));
      sound.setVolume(static_cast<float>(se->volume()));
      sound.setPan(static_cast<float>(se->pan()) / 100.f);
      sound.setPitch(static_cast<float>(se->pitch()) / 100.f);
      sound.play();
    }
    const auto& color = timing.flashColor();
    const Flash flash{{color.r(), color.g(), color.b(), color.intensity()}, static_cast<float>(timing.flashDuration()), static_cast<float>(std::max(1, timing.flashDuration()))};
    switch (timing.flashScope()) {
    case FlashScope::Target:
      m_targetFlash = flash;
      break;
    case FlashScope::Screen:
      m_screenFlash = flash;
      break;
    case FlashScope::Hide_Target:
      m_hideTarget = true;
      m_hideTargetRemaining = static_cast<float>(timing.flashDuration());
      break;
    case FlashScope::None:
      break;
    }
  }
}

void DBAnimationsTab::drawTimings(const float height) {
  GroupBox group(trNOOP("SE and Flash Timing"), "##orpg_animations_timings", {-FLT_MIN, height});
  if (!group.begin()) {
    group.end();
    return;
  }

  const auto& timings = m_selectedAnimation->timings();
  if (ImGui::BeginTable("##orpg_animations_se_flash_timings", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
                        {-FLT_MIN, -ImGui::GetFrameHeightWithSpacing()})) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(trNOOP("Frame"));
    ImGui::TableSetupColumn(trNOOP("Sound Effect"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(trNOOP("Flash"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();
    for (int i = 0; i < static_cast<int>(timings.size()); ++i) {
      const auto& timing = timings[i];
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      // Double clicking a timing edits it
      if (ImGui::Selectable(std::format("#{:03}##timing_{}", timing.frame() + 1, i).c_str(), i == m_selectedTiming, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
        m_selectedTiming = i;
        if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
          editTiming(i);
        }
      }
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(timing.se() ? timing.se()->name().c_str() : "");
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(flashText(timing).c_str());
    }
    ImGui::EndTable();
  }

  {
    ImGui::HBoxLayout layout("##orpg_animations_timing_buttons", {ImGui::GetContentRegionAvail().x, 0});
    layout.addStretch();
    layout.addWidget();
    if (ImGui::Button(trNOOP("Add..."))) {
      editTiming(-1);
    }
    const bool hasSelection = m_selectedTiming >= 0 && m_selectedTiming < static_cast<int>(timings.size());
    ImGui::BeginDisabled(!hasSelection);
    layout.addWidget();
    if (ImGui::Button(trNOOP("Edit..."))) {
      editTiming(m_selectedTiming);
    }
    layout.addWidget();
    if (ImGui::Button(trNOOP("Delete"))) {
      auto edited = timings;
      edited.erase(edited.begin() + m_selectedTiming);
      m_selectedAnimation->setTimings(edited);
      m_selectedTiming = std::min(m_selectedTiming, static_cast<int>(edited.size()) - 1);
    }
    ImGui::EndDisabled();
  }
  group.end();
}

void DBAnimationsTab::editTiming(const int index) {
  m_editIndex = index;
  if (index >= 0) {
    m_editTiming = m_selectedAnimation->timings()[index];
  } else {
    // A new timing starts on the frame being shown, with a white flash
    m_editTiming = Animation::Timing{};
    m_editTiming.setFrame(m_frame);
    Animation::Color color;
    color.setR(255);
    color.setG(255);
    color.setB(255);
    color.setIntensity(255);
    m_editTiming.setFlashColor(color);
    m_editTiming.setFlashDuration(5);
  }
  m_editSe = m_editTiming.se() ? *m_editTiming.se() : Audio{};
  const auto& color = m_editTiming.flashColor();
  m_colorPicker.setValues(color.r(), color.g(), color.b(), color.intensity());
  m_timingDialogOpen = true;
}

void DBAnimationsTab::drawTimingDialog() {
  if (!m_timingDialogOpen) {
    return;
  }

  if (m_timingDialog.begin(trNOOP("SE and Flash Timing"), m_timingDialogOpen)) {
    // The picker comes first so what it changes shows up in the same frame
    if (m_sePicker) {
      if (const auto [closed, confirmed] = m_sePicker->draw(trNOOP("Sound Effect"), "animation_se_picker"); closed) {
        if (confirmed) {
          m_sePicker->audio().acceptChanges();
        } else {
          m_sePicker->audio().restoreOriginal();
        }
        m_sePicker.reset();
      }
    }

    {
      ImGui::FormLayout form("##orpg_animations_timing_form");
      form.addRow(trNOOP("Frame"));
      if (int frame = m_editTiming.frame() + 1; ImGui::SpinInt("##orpg_animations_timing_frame", &frame)) {
        m_editTiming.setFrame(std::clamp(frame, 1, std::max(1, frameCount())) - 1);
      }
      form.addRow(trNOOP("Sound Effect"));
      if (ImGui::EllipsesButton(std::format("{}##orpg_animations_timing_se", m_editSe.name()).c_str(), {-FLT_MIN, 0})) {
        m_sePicker.emplace(AudioEditor::AudioType::SE, m_editSe);
        m_sePicker->setOpen(true);
      }
    }

    GroupBox flashGroup(trNOOP("Flash"), "##orpg_animations_timing_flash", {-FLT_MIN, 0});
    if (flashGroup.begin()) {
      {
        ImGui::HBoxLayout scopes("##orpg_animations_timing_scopes", {ImGui::GetContentRegionAvail().x, 0});
        for (const auto scope : magic_enum::enum_values<FlashScope>()) {
          scopes.addWidget();
          if (ImGui::RadioButton(DecodeEnumName(scope).c_str(), m_editTiming.flashScope() == scope)) {
            m_editTiming.setFlashScope(scope);
          }
        }
      }
      // Hide Target only has a duration
      ImGui::BeginDisabled(m_editTiming.flashScope() == FlashScope::None || m_editTiming.flashScope() == FlashScope::Hide_Target);
      m_colorPicker.draw();
      ImGui::EndDisabled();
      ImGui::BeginDisabled(m_editTiming.flashScope() == FlashScope::None);
      ImGui::FormLayout form("##orpg_animations_timing_duration_form");
      form.addRow(trNOOP("Duration"));
      if (int duration = m_editTiming.flashDuration(); ImGui::SpinInt("##orpg_animations_timings_duration", &duration, 1, 10, trNOOP("%d frames (1/60 sec)"))) {
        m_editTiming.setFlashDuration(std::clamp(duration, 1, 200));
      }
      ImGui::EndDisabled();
    }
    flashGroup.end();

    if (const auto button = m_timingDialog.end(); button == ModalDialog::Button::Ok) {
      Animation::Color color = m_editTiming.flashColor();
      color.setR(m_colorPicker.r());
      color.setG(m_colorPicker.g());
      color.setB(m_colorPicker.b());
      color.setIntensity(m_colorPicker.intensity());
      m_editTiming.setFlashColor(color);
      m_editTiming.setSe(m_editSe);

      // Timings are kept in frame order, like the MV editor keeps them
      auto timings = m_selectedAnimation->timings();
      if (m_editIndex >= 0 && m_editIndex < static_cast<int>(timings.size())) {
        timings[m_editIndex] = m_editTiming;
      } else {
        timings.push_back(m_editTiming);
      }
      std::ranges::stable_sort(timings, {}, &Animation::Timing::frame);
      m_selectedAnimation->setTimings(timings);
      m_selectedTiming = -1;
      m_timingDialogOpen = false;
    } else if (button == ModalDialog::Button::Cancel) {
      m_timingDialogOpen = false;
    }
  }
}

std::optional<UndoRecord> DBAnimationsTab::undoRecord() const {
  if (!m_selectedAnimation) {
    return std::nullopt;
  }
  const int id = m_selectedAnimation->id();
  return UndoRecord::make<Animation>(std::format("animation:{}", id), trFormat("Animation {:04}", id), [id] { return Database::instance()->animations->animation(id); });
}
