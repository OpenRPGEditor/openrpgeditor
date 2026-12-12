#include "Editor/Events/Commands/Dialog_ShowText.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Events/MessagePreview.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/App/Log.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

#include <iostream>
#include <tuple>

std::tuple<bool, bool> Dialog_ShowText::draw() {
  if (isOpen()) {
    ImGui::OpenPopup("###ShowText");
  }
  const auto imageSize = ImGui::GetDPIScaledSize(FaceSheet::faceWidth(), FaceSheet::faceHeight());
  m_faceButtonTexture.setSize(imageSize.x, imageSize.y);

  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  const auto minimumWidth = ImGui::CalcTextSize("#").x * 60;
  const auto minimumWindowSize = ImVec2{imageSize.x + minimumWidth + (ImGui::GetStyle().FramePadding.x * 2), imageSize.y + (ImGui::GetTextLineHeight() * 9) + (ImGui::GetStyle().FramePadding.y * 2)};
  ImGui::SetNextWindowSizeConstraints(minimumWindowSize, {FLT_MAX, FLT_MAX});
  ImGui::SetNextWindowSize(minimumWindowSize, ImGuiCond_Appearing);
  if (ImGui::BeginPopupModal(std::format("{}###ShowText", m_dialogId).c_str(), &m_open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar)) {
    drawPickers();
    if (!m_faceSheet && !m_faceImage.empty()) {
      m_faceSheet.emplace(m_faceImage);
      auto offset = m_faceSheet->getFaceRect(m_faceIndex).min;
      offset.xr() *= m_faceSheet->texture().width();
      offset.yr() *= m_faceSheet->texture().height();
      m_faceButtonTexture.setTexturesToComposite({
          {
              m_faceSheet->texture(),
              Point{m_faceSheet->faceWidth(), m_faceSheet->faceHeight()},
              offset.toPoint(),
              true,
          },
      });
    }
    {
      ImGui::VBoxLayout mainLayout("##show_text_layout", ImGui::GetContentRegionAvail(), 0);
      {
        ImGui::HBoxLayout upperLayout("##show_text_layout_upper", {-1, -1}, 0);
        GroupBox faceGroupBox(trNOOP("Face"), "##face_group");
        if (faceGroupBox.begin()) {
          if (ImGui::ImageButton("##face_button", m_faceButtonTexture.get(), imageSize)) {
            m_facePicker.emplace(m_faceImage, m_faceIndex);
            m_facePicker->setOpen(true);
          }
        }
        faceGroupBox.end();

        {
          ImGui::VBoxLayout textLayout("##show_text_layout_text", {-1, -1}, 0);
          GroupBox textGroupBox(trNOOP("Text"), "##text_group", {-1, 0});
          if (textGroupBox.begin()) {
            ImGui::InputTextMultiline("##show_text_multiline", &m_textLine, ImVec2{ImGui::GetContentRegionAvail().x, (ImGui::GetTextLineHeight() * 4) + (ImGui::GetStyle().FramePadding.y * 2)});
            drawLengthGuideline();
          }
          textGroupBox.end();
          {
            ImGui::HBoxLayout windowSettingsLayout("##show_text_window_settings", {-1, -1}, 0);
            GroupBox backgroundGroup(trNOOP("Background"), "##show_text_background", {ImGui::GetContentRegionAvail().x * .5f, 0});
            if (backgroundGroup.begin()) {
              ImGui::SetNextItemWidth(-1);
              if (ImGui::BeginCombo("##showtext_background", DecodeEnumName(m_background).c_str())) {
                for (auto& bg : magic_enum::enum_values<TextBackground>()) {
                  if (ImGui::Selectable(DecodeEnumName(bg).c_str(), m_background == bg)) {
                    m_background = bg;
                    if (m_background == bg)
                      ImGui::SetItemDefaultFocus();
                  }
                }
                ImGui::EndCombo();
              }
            }
            backgroundGroup.end();
            GroupBox positionGroup(trNOOP("Window Position"), "##show_text_window_position", {ImGui::GetContentRegionAvail().x, 0});
            if (positionGroup.begin()) {
              ImGui::SetNextItemWidth(-1);
              if (ImGui::BeginCombo("##show_text_windowpos", DecodeEnumName(m_position).c_str())) {
                for (auto& pos : magic_enum::enum_values<TextWindowPosition>()) {
                  if (ImGui::Selectable(DecodeEnumName(pos).c_str(), m_position == pos)) {
                    m_position = pos;
                    if (m_position == pos)
                      ImGui::SetItemDefaultFocus();
                  }
                }
                ImGui::EndCombo();
              }
            }
            positionGroup.end();
          }
        }
      }
      mainLayout.addStretch();
      ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetDPIScaledValue(1.5f));
      {
        ImGui::HBoxLayout buttonLayout("##show_text_buttons", {-1, -1}, 0);
        if (ImGui::Checkbox(trNOOP("Batch Entry"), &m_batchEntry)) {
          if (!m_batchEntry && std::ranges::count(m_textLine, '\n') >= 4) {
            int newlineCount = 0;
            size_t pos = 0;
            while ((pos = m_textLine.find('\n', pos)) != std::string::npos) {
              newlineCount++;
              if (newlineCount == 4) {
                m_textLine.erase(pos, m_textLine.length() - pos);
                break;
              }
              pos++;
            }
          }
        }
        buttonLayout.addStretch();
        auto ret = ImGui::ButtonGroup("##show_text_buttons", {trNOOP("Preview..."), trNOOP("OK"), trNOOP("Cancel")});
        if ((ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_KeypadEnter)) && !m_batchEntry && std::ranges::count(m_textLine, '\n') >= 4) {
          ret = 1;
        }
        if (ret == 0) {
          openPreview();
        } else if (ret == 1) {
          // OK
          m_confirmed = true;
          apply();
          ImGui::CloseCurrentPopup();
          setOpen(false);
        } else if (ret == 2) { // Cancel
          ImGui::CloseCurrentPopup();
          setOpen(false);
        }
      }
    }
    ImGui::EndPopup();
  }
  return std::make_tuple(!m_open, m_confirmed);
}

void Dialog_ShowText::drawLengthGuideline() const {
  // A line where the game's message window cuts the text off, which is nearer with a face beside the text. The window's
  // width is measured in the game's 28 pixel font, so it's scaled to the editor's.
  const ImVec2 min = ImGui::GetItemRectMin();
  const ImVec2 max = ImGui::GetItemRectMax();
  const float scale = ImGui::GetFontSize() / MessagePreview::FontSize;
  // The text only scrolls sideways while it's being edited, and the line goes with it
  float scrollX = 0.f;
  if (const ImGuiInputTextState* state = ImGui::GetInputTextState(ImGui::GetItemID()); state && ImGui::IsItemActive()) {
    scrollX = state->Scroll.x;
  }
  const float x = IM_TRUNC(min.x + ImGui::GetStyle().FramePadding.x + MessagePreview::lineWidth(!m_faceImage.empty()) * scale - scrollX) + 0.5f;
  if (x <= min.x || x >= max.x) {
    return;
  }
  ImDrawList* drawList = ImGui::GetWindowDrawList();
  drawList->PushClipRect(min, max, true);
  drawList->AddLine({x, min.y}, {x, max.y}, ImGui::GetColorU32(ImGuiCol_TextDisabled), ImGui::GetDPIScaledValue(1.f));
  drawList->PopClipRect();
}

std::vector<std::vector<std::string>> Dialog_ShowText::messageLines() const {
  std::vector<std::string> lines;
  for (size_t start = 0;;) {
    const size_t end = m_textLine.find('\n', start);
    lines.emplace_back(m_textLine.substr(start, end == std::string::npos ? std::string::npos : end - start));
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  if (!m_batchEntry && lines.size() > MessagePreview::Lines) {
    lines.resize(MessagePreview::Lines);
  }

  std::vector<std::vector<std::string>> messages;
  for (size_t i = 0; i < lines.size(); i += MessagePreview::Lines) {
    const auto begin = lines.begin() + static_cast<std::ptrdiff_t>(i);
    const auto end = lines.begin() + static_cast<std::ptrdiff_t>(std::min(lines.size(), i + MessagePreview::Lines));
    messages.emplace_back(begin, end);
  }
  return messages;
}

void Dialog_ShowText::apply() {
  const int indent = m_command->indent().value_or(getParentIndent().value_or(0));
  const auto setText = [indent](ShowTextCommand& command, const std::vector<std::string>& lines) {
    command.text.clear();
    for (const auto& line : lines) {
      auto* next = new NextTextCommand(indent);
      next->text = line;
      command.addText(next);
    }
  };

  const auto messages = messageLines();
  m_command->faceImage = m_faceImage;
  m_command->faceIndex = m_faceIndex;
  m_command->background = m_background;
  m_command->position = m_position;
  setText(*m_command, messages.front());

  // Each four lines after the first are a Show Text command of their own, with the same face, background and position
  m_moreCommands.clear();
  for (size_t i = 1; i < messages.size(); ++i) {
    auto command = std::make_shared<ShowTextCommand>();
    command->setIndent(indent);
    command->faceImage = m_faceImage;
    command->faceIndex = m_faceIndex;
    command->background = m_background;
    command->position = m_position;
    setText(*command, messages[i]);
    m_moreCommands.emplace_back(std::move(command));
  }
}

std::vector<std::shared_ptr<IEventCommand>> Dialog_ShowText::getBatchCommands() {
  if (m_moreCommands.empty()) {
    return {};
  }
  std::vector<std::shared_ptr<IEventCommand>> commands{m_command};
  commands.insert(commands.end(), m_moreCommands.begin(), m_moreCommands.end());
  return commands;
}

MessagePreview::Message Dialog_ShowText::messageFor(const ShowTextCommand& command) {
  MessagePreview::Message message{command.faceImage, command.faceIndex, command.background, command.position, {}};
  for (const auto& next : command.text) {
    if (next) {
      message.lines.push_back(next->text);
    }
  }
  return message;
}

void Dialog_ShowText::openPreview() {
  // The conversation this message is part of, starting at this one
  std::vector<MessagePreview::Message> messages = m_messagesBefore;
  const size_t first = messages.size();
  for (auto& lines : messageLines()) {
    messages.push_back({m_faceImage, m_faceIndex, m_background, m_position, std::move(lines)});
  }
  messages.insert(messages.end(), m_messagesAfter.begin(), m_messagesAfter.end());
  m_preview.open(std::move(messages), first);
}

void Dialog_ShowText::drawPickers() {
  m_preview.draw();
  if (m_facePicker) {
    if (const auto [closed, confirmed] = m_facePicker->draw(); closed) {
      if (confirmed) {
        m_faceImage = m_facePicker->selectedSheet();
        m_faceSheet.reset();
        m_faceIndex = m_facePicker->faceIndex();
      }
      m_facePicker.reset();
    }
  }
}
