#pragma once

#include <imgui.h>

namespace ImGui {

/**
 * Qt style box layout on top of the stack layout (BeginHorizontal/BeginVertical).
 *
 * The layout begins when constructed and ends when it goes out of scope. Items are added between the calls the same
 * way they would be with QBoxLayout: addWidget() before each widget, addStretch() and addSpacing() between them.
 *
 * Widgets with a stretch factor share the space the rest of the layout doesn't need, along with any stretches, in
 * proportion to their factors. Like the stack layout itself this is based on what was measured in the previous frame.
 */
class BoxLayout {
public:
  enum class Direction {
    Horizontal,
    Vertical,
  };

  /**
   * @p size and @p align work the same as they do for BeginHorizontal()/BeginVertical().
   */
  BoxLayout(Direction direction, const char* id, const ImVec2& size, float align);
  ~BoxLayout();

  BoxLayout(const BoxLayout&) = delete;
  BoxLayout& operator=(const BoxLayout&) = delete;

  /**
   * Announces the next widget, like QBoxLayout::addWidget(), and returns its size along the layout's direction to pass
   * to the widget or SetNextItemWidth().
   *
   * A stretch of 0 leaves the widget at its natural size. Otherwise it's given its share of the free space. Before the
   * layout has been measured once this returns 0, which most widgets treat as their default size.
   */
  float addWidget(float stretch = 0.f);
  /**
   * Whether anything with a stretch has been added this frame.
   */
  [[nodiscard]] bool hasStretch() const { return m_totalStretch > 0.f; }

  /**
   * Adds stretchable empty space, like QBoxLayout::addStretch().
   */
  void addStretch(float stretch = 1.f);

  /**
   * Adds fixed empty space, like QBoxLayout::addSpacing().
   */
  void addSpacing(float size);

private:
  Direction m_direction;
  ImGuiID m_id;

  // Space left over for stretched widgets and stretches, from what was measured in the previous frame
  float m_freeSpace{0.f};
  float m_previousTotalStretch{0.f};

  // What's being measured in this frame
  float m_stretchedSize{0.f};
  float m_totalStretch{0.f};
};

class HBoxLayout : public BoxLayout {
public:
  explicit HBoxLayout(const char* id, const ImVec2& size = {}, const float align = -1.f)
  : BoxLayout(Direction::Horizontal, id, size, align) {}
};

class VBoxLayout : public BoxLayout {
public:
  explicit VBoxLayout(const char* id, const ImVec2& size = {}, const float align = -1.f)
  : BoxLayout(Direction::Vertical, id, size, align) {}
};

/**
 * Qt style form layout, a column of labels next to a column of fields.
 *
 * The label column is as wide as the widest label seen in the previous frame and fields fill the rest of the width,
 * like QFormLayout with its default AllNonFixedFieldsGrow policy.
 */
class FormLayout {
public:
  explicit FormLayout(const char* id);
  ~FormLayout();

  FormLayout(const FormLayout&) = delete;
  FormLayout& operator=(const FormLayout&) = delete;

  /**
   * Starts a row, draws @p label in the label column and sets the next widget up to fill the field column.
   * Text after "##" in the label isn't shown, so a widget's label can be passed as is.
   */
  void addRow(const char* label);

  /**
   * Starts a row whose widget spans both columns.
   */
  void addRow();

private:
  ImGuiID m_id;
  float m_labelWidth{0.f};
  float m_currentLabelWidth{0.f};
};

} // namespace ImGui
