#ifndef ORE_EDITOR_DATABASE_ANIMATIONDETAILS_HPP
#define ORE_EDITOR_DATABASE_ANIMATIONDETAILS_HPP

#include "Editor/Database/AnimationActions.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class AnimationDetails final : public glacier::TreeView {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "AnimationDetails", .category = "Animations", .baseClass = "TreeView", .customRendering = true};

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return DESIGNER_TYPE.name;
  }

  using Writer = std::function<bool(const std::string&, nlohmann::ordered_json, int, int)>;
  AnimationDetails();
  void setWriter(Writer write);
  using FlashPicker = std::function<void(const std::string&, const nlohmann::ordered_json&)>;
  void setFlashPicker(FlashPicker picker);
  using SoundPicker = std::function<void(int, const nlohmann::ordered_json&)>;
  void setSoundPicker(SoundPicker picker);
  bool editInput(const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  [[nodiscard]] bool editing() const;

  [[nodiscard]] glacier::LineEdit* activeInput() const {
    return editing() ? m_input : nullptr;
  }

  [[nodiscard]] bool hasPendingEdit() const {
    return editing() && m_input->text() != m_initialText;
  }

  bool commitEdit();
  void cancelEdit();
  void setGeometry(const glacier::Rect& bounds) override;
  void resetRecord();
  void clearPointer();
  void showFrame(const nlohmann::ordered_json& record, int frame, const nlohmann::ordered_json& sounds, const nlohmann::ordered_json& flashes, const nlohmann::ordered_json* moving,
                 const nlohmann::ordered_json* selected);
  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  [[nodiscard]] bool activeGroup(int row) const;
  void showTracks(const nlohmann::ordered_json& record, int frame, const AnimationActions& actions, std::span<const int> expanded);
  [[nodiscard]] int trackHeight(int track, float width) const;
  void arrangeTracks(std::span<const glacier::Rect> panels);
  [[nodiscard]] glacier::Rect fieldBounds(int row) const;
  [[nodiscard]] bool overTrack(glacier::Vec2 cursor) const;
  [[nodiscard]] bool editableAt(glacier::Vec2 cursor) const;

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  enum class Kind : std::uint8_t {
    Sound,
    Flash,
    Cell,
    Animation,
    Effect,
    Timing,
  };

  struct Source {
    Kind kind;
    std::size_t index;
    auto operator<=>(const Source&) const = default;
  };

  enum class Mode : std::uint8_t {
    Integer,
    Decimal,
    Toggle,
    Choice,
    Filename,
    Sound,
    Color,
  };

  struct Target {
    std::string path;
    nlohmann::ordered_json original;
    Mode mode;
    int low;
    int high;
    int offset;
    int lane;
    int key;
  };

  struct Section {
    Source source;
    bool active;
    std::map<int, Target> fields;
    int track{-1};
    bool sampled{};
  };

  struct Field {
    int row{};
    int track{};
    int column{};
    bool sampled{};
    glacier::Rect bounds;
    glacier::Rect value;
  };

  [[nodiscard]] int inlineRow(glacier::Vec2 cursor) const;
  bool handleInline(const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  void paintInline(glacier::render::Renderer& renderer, const glacier::Theme& theme) const;
  bool m_inline{};
  int m_pointed{-1};
  std::vector<Field> m_fields;
  std::vector<int> m_counts;
  std::vector<int> m_emptyTracks;
  std::vector<glacier::Rect> m_emptyPanels;

  struct Builder;
  [[nodiscard]] glacier::Rect valueRect(int row) const;

  struct PropertyRow {
    int section;
    int child;
  };

  std::vector<PropertyRow> m_rowsBySection;
  void indexRows();
  [[nodiscard]] const Target* fieldAt(int row) const;
  bool activate(int row, int direction = 1);
  bool apply(const Target& target, nlohmann::ordered_json value);
  void positionInput();
  Writer m_writer;
  FlashPicker m_flashPicker;
  SoundPicker m_soundPicker;
  glacier::LineEdit* m_input{};
  int m_pressedField{-1};
  std::optional<Target> m_edit;
  std::string m_initialText;
  std::string m_error;
  [[nodiscard]] int sectionAt(int row) const;
  [[nodiscard]] glacier::detail::ViewScrollBar::Track scrollTrack() const;
  std::vector<Section> m_sections;
  // Store the original index, independent of translated labels, visible rows
  // and the presence of this component on the immediately preceding frame.
  std::map<Source, bool> m_expanded;
  std::map<Kind, bool> m_defaults;
  std::optional<Source> m_active;
  std::optional<Source> m_pressed;
  glacier::detail::ViewScrollBar m_scroll;
  int m_frame = -1;
};
} // namespace editor

#endif
