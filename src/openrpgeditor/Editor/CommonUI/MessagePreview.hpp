#pragma once

#include "Database/Globals.hpp"
#include "Editor/CommonUI/ModalDialog.hpp"
#include "Editor/Graphics/FaceSheet.hpp"
#include "Editor/Graphics/GameWindowBackground.hpp"
#include "Editor/Graphics/IconSheet.hpp"
#include "Editor/Graphics/Texture.hpp"

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

/**
 * Draws a message the way the runtime's Window_Message lays it out: the window in the project's window color, the face
 * and the text, with the text's escape codes applied.
 */
class MessagePreview {
public:
  // Window_Message's measurements, on the 816 by 624 game screen
  static constexpr float ScreenWidth = 816.f;
  static constexpr float ScreenHeight = 624.f;
  static constexpr float Padding = 18.f;
  static constexpr float LineHeight = 36.f;
  static constexpr float FontSize = 28.f;
  static constexpr int Lines = 4;
  // Where the text starts beside a face
  static constexpr float FaceTextX = 168.f;

  struct Message {
    std::string faceName;
    int faceIndex{0};
    TextBackground background{TextBackground::Window};
    TextWindowPosition position{TextWindowPosition::Bottom};
    std::vector<std::string> lines;
  };

  /**
   * How wide a line can be, in game pixels, before the window cuts it off.
   */
  static float lineWidth(bool hasFace) { return ScreenWidth - Padding * 2 - (hasFace ? FaceTextX : 0.f); }

  /**
   * Draws @p message on a game screen at @p origin, scaled by @p scale.
   */
  void draw(ImDrawList* drawList, const ImVec2& origin, float scale, const Message& message);

private:
  void drawWindow(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, float scale);
  void drawText(ImDrawList* drawList, const ImVec2& origin, float scale, const std::string& text);
  [[nodiscard]] static std::string convertEscapeCharacters(const std::string& text);

  std::optional<FaceSheet> m_faceSheet;
  std::string m_faceSheetName;
  std::optional<IconSheet> m_iconSheet;
  std::optional<Texture> m_windowSkin;
  GameWindowBackground m_background;
};

/**
 * Shows the messages a Show Text command makes, a page at a time, like the MV editor's text preview.
 */
class TextPreviewDialog {
public:
  TextPreviewDialog();

  /**
   * Opens the dialog on @p messages, starting at the first.
   */
  /**
   * Opens the preview on @p messages, starting at the one at @p first.
   */
  void open(std::vector<MessagePreview::Message> messages, size_t first = 0);
  [[nodiscard]] bool isOpen() const { return m_open; }
  void draw();

private:
  ModalDialog m_dialog;
  MessagePreview m_preview;
  std::vector<MessagePreview::Message> m_messages;
  int m_page{0};
  bool m_open{false};
};
