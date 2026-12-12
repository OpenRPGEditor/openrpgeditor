#include "Editor/Events/MessagePreview.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include <imgui_internal.h>
#include "orei18n.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>

namespace {
// The text colors of the default window skin, the 32 swatches in the bottom right of Window.png
constexpr std::array<ImU32, 32> TextColors{
    IM_COL32(255, 255, 255, 255), IM_COL32(32, 160, 214, 255),  IM_COL32(255, 120, 76, 255),  IM_COL32(102, 204, 64, 255),  IM_COL32(153, 204, 255, 255), IM_COL32(204, 192, 255, 255),
    IM_COL32(255, 255, 160, 255), IM_COL32(128, 128, 128, 255), IM_COL32(192, 192, 192, 255), IM_COL32(32, 128, 204, 255),  IM_COL32(255, 56, 16, 255),   IM_COL32(0, 160, 16, 255),
    IM_COL32(62, 154, 222, 255),  IM_COL32(160, 152, 255, 255), IM_COL32(255, 204, 32, 255),  IM_COL32(0, 0, 0, 255),       IM_COL32(132, 170, 255, 255), IM_COL32(255, 255, 64, 255),
    IM_COL32(255, 32, 32, 255),   IM_COL32(32, 32, 64, 255),    IM_COL32(224, 128, 64, 255),  IM_COL32(240, 192, 64, 255),  IM_COL32(64, 128, 192, 255),  IM_COL32(64, 192, 240, 255),
    IM_COL32(128, 255, 128, 255), IM_COL32(192, 128, 128, 255), IM_COL32(128, 128, 255, 255), IM_COL32(255, 128, 255, 255), IM_COL32(0, 160, 64, 255),    IM_COL32(0, 224, 96, 255),
    IM_COL32(160, 96, 224, 255),  IM_COL32(192, 128, 255, 255),
};

// Reads the number in brackets after an escape code, like rpg_windows.js's obtainEscapeParam. Returns -1 without one.
int obtainParam(const std::string& text, size_t& index) {
  if (index >= text.size() || text[index] != '[') {
    return -1;
  }
  const size_t close = text.find(']', index);
  if (close == std::string::npos) {
    return -1;
  }
  int value = 0;
  bool any = false;
  for (size_t i = index + 1; i < close; ++i) {
    if (!std::isdigit(static_cast<unsigned char>(text[i]))) {
      return -1;
    }
    value = value * 10 + (text[i] - '0');
    any = true;
  }
  if (!any) {
    return -1;
  }
  index = close + 1;
  return value;
}

// The length of the UTF-8 character starting at @p c
size_t characterLength(const unsigned char c) {
  if (c < 0x80) {
    return 1;
  }
  if ((c >> 5) == 0x6) {
    return 2;
  }
  if ((c >> 4) == 0xE) {
    return 3;
  }
  return 4;
}
} // namespace

std::string MessagePreview::convertEscapeCharacters(const std::string& text) {
  // As Window_Base.convertEscapeCharacters does: \V, \N and \P are replaced by what they name, \G by the currency unit.
  // Variables have no value in the editor, so they show 0.
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size();) {
    if (text[i] != '\\' || i + 1 >= text.size()) {
      out += text[i++];
      continue;
    }
    const char code = static_cast<char>(std::toupper(static_cast<unsigned char>(text[i + 1])));
    size_t next = i + 2;
    if (code == '\\') {
      out += "\x1b\\";
      i = next;
    } else if (code == 'G') {
      out += Database::instance()->system->currencyUnit();
      i = next;
    } else if (code == 'V' || code == 'N' || code == 'P') {
      const int id = obtainParam(text, next);
      if (id < 0) {
        out += text.substr(i, 2);
        i += 2;
        continue;
      }
      if (code == 'V') {
        out += "0";
      } else if (code == 'N') {
        out += Database::instance()->actorName(id);
      } else {
        const auto& party = Database::instance()->system->partyMembers();
        out += id >= 1 && id <= static_cast<int>(party.size()) ? Database::instance()->actorName(party[id - 1]) : "";
      }
      i = next;
    } else {
      // Left for drawing, marked as an escape
      out += '\x1b';
      ++i;
    }
  }
  return out;
}

void MessagePreview::drawWindow(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, const float scale) {
  if (!m_windowSkin) {
    m_windowSkin = ResourceManager::instance()->loadSystemImage("Window");
  }

  // The background is the project's window skin tinted with its window color from the System tab, rendered the same
  // way as that tab's swatch, a little inside the frame
  const auto& tone = Database::instance()->system->windowTone();
  const ImVec2 inner = ImVec2{2.f, 2.f} * scale;
  const int width = static_cast<int>(ScreenWidth);
  const int height = static_cast<int>(LineHeight * Lines + Padding * 2);
  if (m_background.width() != width || m_background.height() != height) {
    m_background.setSize(width, height);
  }
  m_background.update(tone[0], tone[1], tone[2]);
  drawList->AddImage(m_background, min + inner, max - inner, {0.f, 0.f}, {1.f, 1.f}, IM_COL32(255, 255, 255, 192));

  if (!*m_windowSkin) {
    // Without the project's window skin, a frame in its place
    drawList->AddRect(min, max, IM_COL32(230, 230, 230, 255), 4.f * scale, 0, 2.f * scale);
    return;
  }

  // The frame is the top right 96 pixels of the skin drawn as nine slices
  const Texture& skin = *m_windowSkin;
  const ImVec2 texel{1.f / static_cast<float>(skin.width()), 1.f / static_cast<float>(skin.height())};
  const auto uv = [&](const float x, const float y) { return ImVec2{x * texel.x, y * texel.y}; };
  const float corner = 24.f;
  const float c = corner * scale;
  const std::array xs{min.x, min.x + c, max.x - c, max.x};
  const std::array ys{min.y, min.y + c, max.y - c, max.y};
  const std::array us{96.f, 96.f + corner, 192.f - corner, 192.f};
  const std::array vs{0.f, corner, 96.f - corner, 96.f};
  for (int row = 0; row < 3; ++row) {
    for (int column = 0; column < 3; ++column) {
      if (row == 1 && column == 1) {
        continue;
      }
      drawList->AddImage(skin, {xs[column], ys[row]}, {xs[column + 1], ys[row + 1]}, uv(us[column], vs[row]), uv(us[column + 1], vs[row + 1]));
    }
  }
}

void MessagePreview::drawText(ImDrawList* drawList, const ImVec2& origin, const float scale, const std::string& text) {
  ImFont* font = ImGui::GetFont();
  float fontSize = FontSize;
  ImU32 color = TextColors[0];
  ImVec2 pos = origin;
  const std::string converted = convertEscapeCharacters(text);

  for (size_t i = 0; i < converted.size();) {
    if (converted[i] != '\x1b') {
      const size_t length = std::min(characterLength(static_cast<unsigned char>(converted[i])), converted.size() - i);
      const char* begin = converted.data() + i;
      // Text sits on the bottom of the line, which is as tall as the largest text in it
      const float size = fontSize * scale;
      drawList->AddText(font, size, {pos.x, origin.y + (LineHeight * scale - size) / 2}, color, begin, begin + length);
      pos.x += font->CalcTextSizeA(size, FLT_MAX, 0.f, begin, begin + length).x;
      i += length;
      continue;
    }

    // An escape code, as Window_Base.processEscapeCharacter handles them
    ++i;
    if (i >= converted.size()) {
      break;
    }
    if (converted[i] == '\\') {
      drawList->AddText(font, fontSize * scale, pos, color, "\\");
      pos.x += font->CalcTextSizeA(fontSize * scale, FLT_MAX, 0.f, "\\").x;
      ++i;
      continue;
    }
    // Codes are letters, like C and PX
    std::string code;
    while (i < converted.size() && std::isalpha(static_cast<unsigned char>(converted[i])) && code.size() < 2) {
      code += static_cast<char>(std::toupper(static_cast<unsigned char>(converted[i])));
      ++i;
      if (code != "P") {
        break;
      }
    }
    if (code.empty()) {
      // \{ and \}, and the waits, which don't change what's shown
      const char symbol = converted[i++];
      if (symbol == '{' && fontSize <= 84.f) {
        fontSize += 12.f;
      } else if (symbol == '}' && fontSize >= 24.f) {
        fontSize -= 12.f;
      }
      continue;
    }
    const int param = obtainParam(converted, i);
    if (code == "C" && param >= 0) {
      color = TextColors[param % TextColors.size()];
    } else if (code == "I" && param >= 0) {
      if (!m_iconSheet) {
        m_iconSheet.emplace("IconSet");
      }
      if (m_iconSheet->texture()) {
        const auto& [uv0, uv1] = m_iconSheet->rectForId(param);
        const ImVec2 min = pos + ImVec2{2.f, 2.f} * scale;
        drawList->AddImage(m_iconSheet->texture(), min, min + ImVec2{32.f, 32.f} * scale, {uv0.x(), uv0.y()}, {uv1.x(), uv1.y()});
      }
      pos.x += (IconSheet::iconWidth() + 4.f) * scale;
    } else if (code == "PX" && param >= 0) {
      pos.x = origin.x + static_cast<float>(param) * scale;
    }
  }
}

void MessagePreview::draw(ImDrawList* drawList, const ImVec2& origin, const float scale, const Message& message) {
  const float windowHeight = LineHeight * Lines + Padding * 2;
  float y = ScreenHeight - windowHeight;
  if (message.position == TextWindowPosition::Top) {
    y = 0.f;
  } else if (message.position == TextWindowPosition::Middle) {
    y = (ScreenHeight - windowHeight) / 2;
  }
  const ImVec2 min = origin + ImVec2{0.f, y} * scale;
  const ImVec2 max = min + ImVec2{ScreenWidth, windowHeight} * scale;

  if (message.background == TextBackground::Window) {
    drawWindow(drawList, min, max, scale);
  } else if (message.background == TextBackground::Dim) {
    // A dark band, fading out at its top and bottom like Window_Base's dimmer
    const float fade = windowHeight / 4 * scale;
    drawList->AddRectFilledMultiColor(min, {max.x, min.y + fade}, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 153), IM_COL32(0, 0, 0, 153));
    drawList->AddRectFilled({min.x, min.y + fade}, {max.x, max.y - fade}, IM_COL32(0, 0, 0, 153));
    drawList->AddRectFilledMultiColor({min.x, max.y - fade}, max, IM_COL32(0, 0, 0, 153), IM_COL32(0, 0, 0, 153), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
  }

  const ImVec2 contents = min + ImVec2{Padding, Padding} * scale;
  const bool hasFace = !message.faceName.empty();
  if (hasFace) {
    if (!m_faceSheet || m_faceSheetName != message.faceName) {
      m_faceSheet.emplace(message.faceName);
      m_faceSheetName = message.faceName;
    }
    if (m_faceSheet->texture()) {
      const auto [faceMin, faceMax] = m_faceSheet->getFaceRect(message.faceIndex);
      drawList->AddImage(m_faceSheet->texture(), contents, contents + ImVec2{FaceSheet::faceWidth(), FaceSheet::faceHeight()} * scale, {faceMin.x(), faceMin.y()}, {faceMax.x(), faceMax.y()});
    }
  }

  // Lines past the window's last are cut off, as in game
  drawList->PushClipRect(contents, max - ImVec2{Padding, Padding} * scale, true);
  const float x = hasFace ? FaceTextX : 0.f;
  for (int line = 0; line < static_cast<int>(message.lines.size()) && line < Lines; ++line) {
    drawText(drawList, contents + ImVec2{x, LineHeight * static_cast<float>(line)} * scale, scale, message.lines[line]);
  }
  drawList->PopClipRect();
}

TextPreviewDialog::TextPreviewDialog()
// As wide as the text needs to be read, and as tall as the game screen is at that width, which the dialog grows to fit
: m_dialog("text_preview_dialog", 90, 4) {}

void TextPreviewDialog::open(std::vector<MessagePreview::Message> messages, const size_t first) {
  m_messages = std::move(messages);
  m_page = static_cast<int>(std::min(first, m_messages.empty() ? 0 : m_messages.size() - 1));
  m_open = !m_messages.empty();
}

void TextPreviewDialog::draw() {
  if (!m_open) {
    return;
  }

  if (m_dialog.begin(trNOOP("Preview"), m_open)) {
    // The game screen, scaled to the dialog's width
    const float width = std::max(ImGui::GetContentRegionAvail().x, ImGui::GetDPIScaledValue(408.f));
    const float scale = width / MessagePreview::ScreenWidth;
    const ImVec2 size{width, MessagePreview::ScreenHeight * scale};
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(origin, origin + size, IM_COL32(48, 64, 48, 255));
    drawList->PushClipRect(origin, origin + size, true);
    m_preview.draw(drawList, origin, scale, m_messages[m_page]);
    drawList->PopClipRect();

    // Stepping through the messages a batch makes
    auto& buttons = m_dialog.beginButtonBox();
    const int count = static_cast<int>(m_messages.size());
    ImGui::BeginDisabled(m_page == 0);
    buttons.addWidget();
    if (ImGui::ArrowButton("##text_preview_previous", ImGuiDir_Left)) {
      --m_page;
    }
    ImGui::EndDisabled();
    buttons.addWidget();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(std::format("{} / {}", m_page + 1, count).c_str());
    ImGui::BeginDisabled(m_page + 1 >= count);
    buttons.addWidget();
    if (ImGui::ArrowButton("##text_preview_next", ImGuiDir_Right)) {
      ++m_page;
    }
    ImGui::EndDisabled();

    if (const auto button = m_dialog.end(); button == ModalDialog::Button::Ok || button == ModalDialog::Button::Cancel) {
      m_open = false;
    }
  }
}
