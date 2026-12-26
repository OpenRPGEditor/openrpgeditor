#pragma once

#include "glacier/widgets/buttons/PushButton.hpp"
#include <array>
#include <chrono>
#include <nlohmann/json.hpp>
#include <optional>

namespace editor {
class AnimationTimeline final : public glacier::Widget {
public:
  AnimationTimeline();

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "AnimationTimeline";
  }

  [[nodiscard]] glacier::Size sizeHint() const override {
    return {600, 144};
  }

  [[nodiscard]] glacier::Size minimumSizeHint() const override {
    return {340, 124};
  }

  void setGeometry(const glacier::Rect& rect) override;
  void setRecord(const nlohmann::ordered_json& record, std::string_view slot = {});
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
  void advance(std::chrono::steady_clock::time_point now);
  bool addKey(int lane);
  bool deleteKey();
  glacier::Signal<int> frameChanged;
  glacier::Signal<int, int> framesPlayed;
  glacier::Signal<> playbackCancelled;
  glacier::Signal<std::string, int> keySelected;
  glacier::Signal<std::string, nlohmann::ordered_json> trackChanged;

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Lane {
    std::string key;
    std::string label;
    nlohmann::ordered_json entries;
    glacier::PushButton* add{};
  };

  void movePlayhead(int frame);
  int visibleFrames() const;
  int frameAt(float x) const;
  float frameX(int frame) const;
  glacier::Rect laneRect(int lane) const;
  int keyAt(int lane, int frame) const;
  void selectKey(int lane, int index);
  void moveKey();
  void cancelDrag();
  void stepKey(int direction);
  std::array<Lane, 2> m_lanes;
  glacier::PushButton* m_play{};
  glacier::PushButton* m_previous{};
  glacier::PushButton* m_next{};
  glacier::PushButton* m_remove{};
  glacier::PushButton* m_pressed{};
  nlohmann::ordered_json m_id;
  bool m_cells = false;
  bool m_playing = false;
  int m_count = 0;
  int m_length = 1;
  int m_first = 0;
  int m_frame = 0;
  int m_lane = -1;
  int m_index = -1;
  enum class Drag {
    None,
    Scrub,
    Key
  };

  Drag m_drag = Drag::None;
  glacier::Vec2 m_cursor{};
  std::optional<std::chrono::steady_clock::time_point> m_start;
  bool m_finished{};
  bool m_resume{};
  int m_from = 0;
};
} // namespace editor
