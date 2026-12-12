#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <string>
#include <string_view>

/**
 * A framed box with a title on its top edge, like QGroupBox. With @p checked the title is a checkbox and the contents are
 * disabled while it's unchecked.
 *
 * The box is drawn in the current window. Its contents see the inside of the box as their content region, so widgets
 * and layouts with a negative size fill the box rather than the window.
 *
 * Sizes work like they do for child windows: positive is fixed, negative is relative to the available space and 0 fits
 * the contents.
 */
class GroupBox {
public:
  GroupBox(std::string_view title, std::string_view id, const ImVec2& size = {0, 0}, bool* checked = nullptr);

  bool begin();
  void end();

  [[nodiscard]] bool isChecked() const { return m_checked ? *m_checked : false; }
  [[nodiscard]] bool wasClicked() const { return m_clicked; }

private:
  void drawTitle();

  std::string m_title;
  std::string m_id;
  ImVec2 m_size;
  bool* m_checked = nullptr;
  bool m_clicked = false;

  bool m_visible{false};
  bool m_beginCalled{false};
  ImGuiID m_stateId{0};
  ImVec2 m_start;
  ImRect m_frame;
  float m_outerWidth{0.f};
  float m_outerHeight{0.f};
  bool m_autoWidth{false};
  bool m_autoHeight{false};
  ImVec2 m_titleSize;
  ImDrawListSplitter m_splitter;
  ImRect m_backupWorkRect;
  ImRect m_backupContentRegionRect;
  float m_backupTextBaseOffset{0.f};
};
