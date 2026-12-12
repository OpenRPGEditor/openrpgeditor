#include "Editor/Events/Commands/Dialog_ShowText.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"

#include "Editor/Graphics/FaceSheet.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

#include <algorithm>

void Dialog_ShowText::drawContents() {
  ImGui::HBoxLayout upperLayout("##show_text_layout_upper", {-1, -1}, 0);
  GroupBox faceGroupBox(trNOOP("Face"), "##face_group");
  if (faceGroupBox.begin()) {
    m_face.draw("##face_button", ImGui::GetDPIScaledSize(FaceSheet::faceWidth(), FaceSheet::faceHeight()));
  }
  faceGroupBox.end();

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
      ImGui::EnumCombo("##showtext_background", m_background);
    }
    backgroundGroup.end();
    GroupBox positionGroup(trNOOP("Window Position"), "##show_text_window_position", {ImGui::GetContentRegionAvail().x, 0});
    if (positionGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      ImGui::EnumCombo("##show_text_windowpos", m_position);
    }
    positionGroup.end();
  }

  // Without batch entry a message is four lines, Enter on the fourth confirms it rather than starting a fifth
  if ((ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_KeypadEnter)) && !m_batchEntry && std::ranges::count(m_textLine, '\n') >= 4) {
    accept();
  }
}

void Dialog_ShowText::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  if (ImGui::Checkbox(trNOOP("Batch Entry"), &m_batchEntry) && !m_batchEntry) {
    // Back to one message: the lines after its four go
    int newlineCount = 0;
    for (size_t pos = 0; (pos = m_textLine.find('\n', pos)) != std::string::npos; ++pos) {
      if (++newlineCount == 4) {
        m_textLine.erase(pos);
        break;
      }
    }
  }
  if (ImGui::Button(trNOOP("Preview..."))) {
    openPreview();
  }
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
  const float x = IM_TRUNC(min.x + ImGui::GetStyle().FramePadding.x + MessagePreview::lineWidth(!m_face.sheet().empty()) * scale - scrollX) + 0.5f;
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

void Dialog_ShowText::save() {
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
  m_command->faceImage = m_face.sheet();
  m_command->faceIndex = m_face.index();
  m_command->background = m_background;
  m_command->position = m_position;
  setText(*m_command, messages.front());

  // Each four lines after the first are a Show Text command of their own, with the same face, background and position
  m_moreCommands.clear();
  for (size_t i = 1; i < messages.size(); ++i) {
    auto command = std::make_shared<ShowTextCommand>();
    command->setIndent(indent);
    command->faceImage = m_face.sheet();
    command->faceIndex = m_face.index();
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
    messages.push_back({m_face.sheet(), m_face.index(), m_background, m_position, std::move(lines)});
  }
  messages.insert(messages.end(), m_messagesAfter.begin(), m_messagesAfter.end());
  m_preview.open(std::move(messages), first);
}

void Dialog_ShowText::drawPickers() {
  m_preview.draw();
  m_face.drawPicker();
}
