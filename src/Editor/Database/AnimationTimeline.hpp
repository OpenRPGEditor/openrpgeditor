#pragma once

#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/AnimationActions.hpp"
#include "Editor/Graphics/AnimationPlayback.hpp"
#include "Editor/Graphics/EffectLifetime.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/core/DisclosureIndicator.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace glacier {
class JsonLayout;
class LineEdit;
class ScrollArea;
} // namespace glacier

namespace editor {
class AnimationDetails;
class AnimationTrackChoices;

class AnimationTimeline final : public glacier::Widget {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "AnimationTimeline", .category = "Animations", .baseClass = "Widget", .customRendering = true};

  AnimationTimeline();

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return DESIGNER_TYPE.name;
  }

  [[nodiscard]] glacier::Size sizeHint() const override {
    return {.width = 600, .height = detailsVisible() ? 334.F : 222.F};
  }

  [[nodiscard]] glacier::Size minimumSizeHint() const override {
    return {.width = 340, .height = 124};
  }

  void setGeometry(const glacier::Rect& rect) override;
  void setRecord(const nlohmann::ordered_json& record, std::string_view slot = {});
  void setEffectLifetime(EffectLifetime lifetime);
  void setSheets(const std::array<glacier::Image, 2>& sheets);

  [[nodiscard]] const AnimationActions& actions() const noexcept {
    return m_actions;
  }

  [[nodiscard]] glacier::Rect actionBounds(int row, int frame) const;
  [[nodiscard]] glacier::Rect keyBounds(int row, int frame) const;
  [[nodiscard]] glacier::Rect disclosureBounds(int row) const;
  [[nodiscard]] glacier::Rect eyeBounds(int row) const;
  [[nodiscard]] bool expanded(int row) const;
  void setExpanded(int row, bool open);
  [[nodiscard]] bool trackVisible(int row) const;
  void setTrackVisible(int row, bool visible);
  void setAllTracksVisible(bool visible);

  [[nodiscard]] const AnimationPlayback& playback() const noexcept {
    return m_playback;
  }

  bool scrollToProperty(int row);
  void fitFrames();
  void setFrameWidth(float width);

  [[nodiscard]] float frameWidth() const noexcept {
    return m_step;
  }

  bool insertFrame(int row = -1);
  // A slot of -1 places a new cell without replacing an existing one.
  // Return the authored slot, or -1 when the edit cannot be committed.
  int placeCell(int slot, int pattern, int offsetX, int offsetY);
  bool selectCell(int slot);

  [[nodiscard]] int selectedCell() const noexcept {
    return m_cell;
  }

  void clearCellSelection() noexcept {
    m_cell = -1;
  }

  using RecordWriter = std::function<bool(const nlohmann::ordered_json&, nlohmann::ordered_json)>;
  void setRecordWriter(RecordWriter write);
  // The host validates the snapshot and commits the existing scalar or array
  // through its document history. Designer previews remain read-only.
  using PropertyWriter = std::function<bool(const nlohmann::ordered_json&, const std::string&, nlohmann::ordered_json)>;
  void setPropertyWriter(PropertyWriter write);
  using FlashPicker = std::function<void(const nlohmann::ordered_json&, const std::string&, const nlohmann::ordered_json&)>;
  void setFlashPicker(FlashPicker picker);
  using SoundPicker = std::function<void(int, const nlohmann::ordered_json&)>;
  void setSoundPicker(SoundPicker picker);
  // Validate and persist a lane before changing the timeline or notifying observers.
  void setTrackWriter(PropertyWriter write);
  [[nodiscard]] glacier::LineEdit* propertyInput() const;
  [[nodiscard]] bool editingProperty() const;
  [[nodiscard]] bool hasPendingProperty() const;
  bool commitProperty();
  bool handleEvent(const glacier::render::InputEvent& event);

  // The database and API use zero-based frames. Captions start at one.
  [[nodiscard]] int frame() const noexcept {
    return m_frame;
  }

  void setFrame(int frame);

  [[nodiscard]] bool isPlaying() const noexcept {
    return m_playing;
  }

  void setPlaying(bool playing);
  void finishPlayback();
  [[nodiscard]] bool detailsVisible() const;
  [[nodiscard]] bool looping() const;
  void setLooping(bool loop);
  void advance(std::chrono::steady_clock::time_point now);
  bool addKey(int lane);
  bool deleteKey();
  glacier::Signal<int> frameChanged;
  glacier::Signal<> playbackCancelled;
  glacier::Signal<> playbackChanged;
  glacier::Signal<> detailsToggled;
  // Inclusive range of newly played frames. Scrubbing never triggers sounds.
  glacier::Signal<int, int> framesPlayed;
  glacier::Signal<std::string, int> keySelected;
  glacier::Signal<std::string, nlohmann::ordered_json> trackChanged;

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  static constexpr float GUTTER = 144;
  static constexpr float HEADER = 63;

  struct Lane {
    std::string key;
    nlohmann::ordered_json entries;
    glacier::PushButton* add{};
  };

  void movePlayhead(int frame);
  void refreshLabels();
  void updateDetails();
  [[nodiscard]] float trackHeight() const;
  [[nodiscard]] glacier::Rect trackRect() const;
  [[nodiscard]] int visibleFrames() const;
  [[nodiscard]] int frameAt(float pointerX) const;
  using Action = AnimationActions::Action;
  using Kind = AnimationActions::Kind;
  using Scroll = glacier::detail::ViewScrollBar;
  using TrackKey = std::pair<Kind, int>;
  [[nodiscard]] int firstVisibleRow() const;
  [[nodiscard]] int lastVisibleRow() const;
  [[nodiscard]] int detailRow(glacier::Vec2 cursor) const;
  void changeExpansion();
  void setupTrackList();
  void closeTrackList();
  void syncTrackList();
  void placeTrackList();
  void visibilityEdited();
  void updatePlayback();
  bool handleTrackList(const glacier::render::InputEvent& event);
  [[nodiscard]] int rowAt(float pointerY) const;
  [[nodiscard]] Kind timingKind(int lane) const;
  [[nodiscard]] int laneFor(Kind kind) const;
  [[nodiscard]] glacier::Rect rowRect(int row) const;
  [[nodiscard]] Scroll::Track scrollTrack() const;
  [[nodiscard]] bool selected(const Action& action) const;
  [[nodiscard]] bool onHandle(const Action& action, float pointerX) const;
  void rebuildRows();
  void layoutRows();
  void dragTo(float pointerX, float pointerY);
  void dropAction();
  bool applyChange(std::optional<AnimationActions::Change> change);
  void paintActions(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  void selectKey(int lane, int index);
  void moveKey();
  [[nodiscard]] bool writeTrack(const std::string& key, const nlohmann::ordered_json& entries) const;
  void clearPointer();
  void cancelDrag();
  void stepKey(int direction);
  std::array<Lane, 2> m_lanes;
  AnimationActions m_actions;
  std::array<glacier::Image, 2> m_sheets;
  EffectLifetime m_lifetime;
  Scroll m_scroll;
  RecordWriter m_writeRecord;
  PropertyWriter m_writeTrack;
  std::set<TrackKey> m_overrides;
  std::set<TrackKey> m_hidden;
  AnimationPlayback m_playback;
  std::map<TrackKey, glacier::DisclosureIndicator> m_arrows;
  std::vector<TrackKey> m_trackKeys;
  std::vector<int> m_tops;
  std::vector<glacier::Rect> m_panels;
  int m_height{};
  int m_scrollY{};
  int m_selectedTrack{-1};
  int m_pressedTrack{-1};
  int m_playbackTrack{-1};
  int m_playbackFrame{-1};
  int m_pressedEye{-1};
  int m_hoverEye{-1};
  int m_hoverTrack{-1};
  bool m_fit{true};
  float m_step{13};
  std::optional<Action> m_grab;
  int m_offset{};
  int m_target{};
  int m_targetRow{-1};
  int m_origin{};
  int m_cell{-1};
  glacier::JsonLayout* m_controls{};
  glacier::ScopedConnection m_translation;
  glacier::PushButton* m_play{};
  glacier::PushButton* m_previous{};
  glacier::PushButton* m_next{};
  glacier::PushButton* m_remove{};
  glacier::PushButton* m_loop{};
  glacier::PushButton* m_toggle{};
  glacier::PushButton* m_tracks{};
  glacier::ScrollArea* m_trackList{};
  AnimationTrackChoices* m_choices{};
  glacier::PushButton* m_insert{};
  AnimationDetails* m_details{};
  glacier::PushButton* m_pressed{};
  nlohmann::ordered_json m_id;
  nlohmann::ordered_json m_record;
  bool m_cells = false;
  bool m_playing = false;
  bool m_finished = false;
  bool m_resume = false;
  int m_count = 0;
  int m_length = 1;
  int m_first = 0;
  int m_pageFrames = 1;
  int m_frame = 0;
  int m_lane = -1;
  int m_index = -1;
  enum class Drag {
    None,
    Scrub,
    Key,
    Resize,
  };

  Drag m_drag = Drag::None;
  ViewPointer m_pointer;
  bool m_rtl{};
  std::optional<std::chrono::steady_clock::time_point> m_start;
  std::int64_t m_cycle{};
  int m_from = 0;
};
} // namespace editor
