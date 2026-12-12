#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui_stacklayout.h>

#include <algorithm>

namespace {
// Like a child window: a negative size is relative to the space available, 0 fits the contents and the result is a whole
// number of pixels
float resolveSize(const float size, const float available) { return IM_TRUNC(size < 0.f ? std::max(4.f, available + size) : size); }
} // namespace

GroupBox::GroupBox(const std::string_view title, const std::string_view id, const ImVec2& size, bool* checked)
: m_title(title)
, m_id(id)
, m_size(size)
, m_checked(checked) {}

bool GroupBox::begin() {
  m_beginCalled = true;
  m_clicked = false;

  ImGuiWindow* window = ImGui::GetCurrentWindow();
  m_visible = !window->SkipItems;
  if (!m_visible) {
    return false;
  }

  const ImGuiStyle& style = ImGui::GetStyle();
  m_stateId = ImGui::GetID(m_id.c_str());
  m_start = window->DC.CursorPos;
  const ImVec2 available = ImGui::GetContentRegionAvail();

  // The frame starts halfway down the title so the title sits on its top edge
  const float titleOffset = m_title.empty() ? 0.f : ImGui::GetFontSize() / 2 + style.ItemSpacing.y;
  m_autoWidth = m_size.x == 0.f;
  m_autoHeight = m_size.y == 0.f;

  // Negative sizes are relative to the space around the box and then once more within it, the frame is inset from the
  // box's edge by the same amount
  m_outerWidth = resolveSize(m_size.x, available.x);
  m_outerHeight = resolveSize(m_size.y, available.y);
  float frameWidth = m_size.x < 0.f ? resolveSize(m_size.x, m_outerWidth) : m_outerWidth;
  // A fixed height is the height of the whole box, the frame fits below the title
  const float frameHeight = m_size.y < 0.f ? resolveSize(m_size.y, m_outerHeight - titleOffset) : IM_TRUNC(m_size.y - titleOffset);
  if (m_autoWidth) {
    // Until the contents have been measured once they get the space the box would have had
    frameWidth = window->StateStorage.GetFloat(ImHashStr("width", 0, m_stateId), available.x);
  }
  // On a whole pixel like a window would be
  const float frameTop = IM_TRUNC(m_start.y + titleOffset);
  m_frame = ImRect(m_start.x, frameTop, m_start.x + frameWidth, frameTop + frameHeight);

  ImGui::PushID(m_id.c_str());
  ImGui::BeginGroup();
  // The box is a single item to any layout it's in, the contents are laid out on their own and start on a line of their
  // own, so text isn't offset to line up with whatever came before the box
  ImGui::SuspendLayout();
  m_backupTextBaseOffset = window->DC.CurrLineTextBaseOffset;
  window->DC.CurrLineTextBaseOffset = 0.f;

  // From the bottom up: the box's frame, the contents, the title's frame and the title. Frames are drawn once the size of
  // what they surround is known.
  m_splitter.Split(window->DrawList, 4);
  drawTitle();
  m_splitter.SetCurrentChannel(window->DrawList, 1);

  // The contents see the inside of the frame as their content region
  m_backupWorkRect = window->WorkRect;
  m_backupContentRegionRect = window->ContentRegionRect;
  const ImVec2 contentMax = m_frame.Max - style.FramePadding;
  window->WorkRect.Max.x = window->ContentRegionRect.Max.x = contentMax.x;
  if (!m_autoHeight) {
    window->WorkRect.Max.y = window->ContentRegionRect.Max.y = contentMax.y;
  }

  ImRect clip(-FLT_MAX, -FLT_MAX, FLT_MAX, FLT_MAX);
  if (!m_autoWidth) {
    clip.Min.x = m_frame.Min.x + style.FrameBorderSize;
    clip.Max.x = m_frame.Max.x - style.FrameBorderSize;
  }
  if (!m_autoHeight) {
    clip.Min.y = m_frame.Min.y + style.FrameBorderSize;
    clip.Max.y = m_frame.Max.y - style.FrameBorderSize;
  }
  ImGui::PushClipRect(clip.Min, clip.Max, true);

  ImGui::SetCursorScreenPos(m_frame.Min + style.FramePadding);
  ImGui::BeginGroup();
  if (!m_title.empty()) {
    // Keep the contents clear of the part of the title that hangs into the frame
    ImGui::Dummy({m_titleSize.x, m_titleSize.y / 2});
  }
  ImGui::BeginDisabled(m_checked && !*m_checked);
  return true;
}

void GroupBox::drawTitle() {
  if (m_title.empty()) {
    m_titleSize = {};
    return;
  }

  // The title sits in a small frame of its own, just inside the left edge of the box
  const ImGuiStyle& style = ImGui::GetStyle();
  ImDrawList* drawList = ImGui::GetWindowDrawList();
  const ImVec2 titlePos{m_start.x + style.FramePadding.x + style.FrameBorderSize, m_start.y};
  m_splitter.SetCurrentChannel(drawList, 3);
  ImGui::SetCursorScreenPos(titlePos + style.FramePadding);
  if (!m_checked) {
    ImGui::TextUnformatted(m_title.c_str());
  } else {
    ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, style.FramePadding.y * 0.70f);
    m_clicked = ImGui::SizeableCheckbox(m_title.c_str(), m_checked, ImGui::GetFrameHeight() * 0.65f);
    ImGui::PopStyleVar();
  }
  // On a whole pixel like a window would be
  m_titleSize = ImTrunc(ImGui::GetItemRectSize() + style.FramePadding * 2);

  m_splitter.SetCurrentChannel(drawList, 2);
  const ImRect titleFrame(titlePos, titlePos + m_titleSize);
  drawList->AddRectFilled(titleFrame.Min, titleFrame.Max, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
  if (style.FrameBorderSize > 0.f) {
    drawList->AddRect(titleFrame.Min, titleFrame.Max, ImGui::GetColorU32(ImGuiCol_Border), style.FrameRounding, 0, style.FrameBorderSize);
  }
}

void GroupBox::end() {
  IM_ASSERT(m_beginCalled && "GroupBox::begin not called");
  m_beginCalled = false;
  if (!m_visible) {
    return;
  }

  const ImGuiStyle& style = ImGui::GetStyle();
  ImGuiWindow* window = ImGui::GetCurrentWindow();

  ImGui::EndDisabled();
  ImGui::EndGroup();
  const ImRect contents(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
  ImGui::PopClipRect();
  window->WorkRect = m_backupWorkRect;
  window->ContentRegionRect = m_backupContentRegionRect;

  if (m_autoWidth) {
    m_frame.Max.x = contents.Max.x + style.FramePadding.x;
    m_outerWidth = m_frame.GetWidth();
    window->StateStorage.SetFloat(ImHashStr("width", 0, m_stateId), m_frame.GetWidth());
  }
  if (m_autoHeight) {
    m_frame.Max.y = contents.Max.y + style.FramePadding.y;
  }

  m_splitter.SetCurrentChannel(window->DrawList, 0);
  window->DrawList->AddRectFilled(m_frame.Min, m_frame.Max, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
  if (style.FrameBorderSize > 0.f) {
    window->DrawList->AddRect(m_frame.Min, m_frame.Max, ImGui::GetColorU32(ImGuiCol_Border), style.FrameRounding, 0, style.FrameBorderSize);
  }
  m_splitter.Merge(window->DrawList);

  // The box takes up the full size it was given, even where the frame is inset from it
  const float bottom = m_autoHeight ? m_frame.Max.y : m_start.y + m_outerHeight;
  window->DC.CursorMaxPos = ImMax(window->DC.CursorMaxPos, ImVec2(m_start.x + m_outerWidth, bottom));
  window->DC.CurrLineTextBaseOffset = m_backupTextBaseOffset;
  ImGui::ResumeLayout();
  ImGui::EndGroup();
  ImGui::PopID();
}
