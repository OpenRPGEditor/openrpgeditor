#pragma once
#include "Database/EventCommands/Plugin.hpp"
#include "Database/EventCommands/ShowText.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/MessagePreview.hpp"
#include "Editor/Widgets/ImageButtons.hpp"

struct Dialog_ShowText : EventCommandDialog<ShowTextCommand> {
  Dialog_ShowText() = delete;
  explicit Dialog_ShowText(const std::string& name, const std::shared_ptr<ShowTextCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShowText", 80, 9) {
    m_face.set(m_command->faceImage, m_command->faceIndex);
    m_background = m_command->background;
    m_position = m_command->position;
    for (const auto& str : m_command->text) {
      m_textLine += (m_textLine.empty() ? "" : "\n") + str->text;
    };
  }
  /**
   * With batch entry and more than four lines, this command followed by a Show Text command for each four lines after
   * its own. Otherwise nothing, as the command is all there is.
   */
  std::vector<std::shared_ptr<IEventCommand>> getBatchCommands() override;

  /**
   * The messages of the Show Text commands right before and after this one in the command list, which the preview
   * shows around this one's so the conversation can be read through.
   */
  void setSurroundingMessages(std::vector<MessagePreview::Message> before, std::vector<MessagePreview::Message> after) {
    m_messagesBefore = std::move(before);
    m_messagesAfter = std::move(after);
  }
  /**
   * The message @p command shows.
   */
  [[nodiscard]] static MessagePreview::Message messageFor(const ShowTextCommand& command);

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  // Makes the command and the commands batch entry adds after it from the text
  void save() override;

private:
  void drawLengthGuideline() const;
  void openPreview();
  /**
   * The text's lines, four to a message: one message, or with batch entry as many as the lines need. These are the
   * Show Text commands OK makes, and the messages the preview shows.
   */
  [[nodiscard]] std::vector<std::vector<std::string>> messageLines() const;
  FaceImageButton m_face;
  TextBackground m_background;
  TextWindowPosition m_position;
  std::string m_textLine;

  bool m_batchEntry{false};
  TextPreviewDialog m_preview;
  std::vector<std::shared_ptr<ShowTextCommand>> m_moreCommands;
  std::vector<MessagePreview::Message> m_messagesBefore;
  std::vector<MessagePreview::Message> m_messagesAfter;
};