#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace editor {
class AnimationActions final {
public:
  using Json = nlohmann::ordered_json;

  enum class Kind : std::uint8_t {
    Cell,
    Effect,
    Sound,
    Flash,
    Timing,
  };

  // Index refers to the original timing array, or frames[index][slot].
  // A combined MV timing has the same index on both component rows.
  struct Action {
    Kind kind{};
    int index{-1};
    int slot{-1};
    int frame{};
    int length{1};
    int pattern{-1};
    std::string label;
  };

  struct Interval {
    int first{};
    int end{};
    bool operator==(const Interval&) const = default;
  };

  struct Row {
    Kind kind{};
    int slot{-1};
    std::string label;
    std::vector<Action> actions;
    std::vector<Interval> intervals;
    // Visual grouping only. Every key keeps its own hit target and data.
    std::vector<Interval> resourceRuns;
    // First named sheet referenced by a key in this track, in frame order.
    int firstSheet{-1};
  };

  // One replacement for the document's normal undo and dirty tracking.
  // Index identifies the moved key in the returned array.
  struct Change {
    std::string key;
    Json entries;
    int index{-1};
  };

  struct CellSource {
    std::string name;
    int hue{};
    int x{};
    int y{};
    static constexpr int SIZE = 192;
  };

  struct Sample {
    Action key;
    Json value;
    bool keyed{};
    int frame{};
  };

  struct Insertion {
    Json record;
    int frame{};
  };

  void setRecord(const Json& record, int effectFrames = 0, bool includeEffectSettings = false);

  [[nodiscard]] const std::vector<Row>& rows() const noexcept {
    return m_rows;
  }

  // Bars are half-open. Row and frame numbers are zero-based.
  [[nodiscard]] const Action* at(int row, int frame) const;
  [[nodiscard]] std::optional<Sample> sample(const Json& record, int row, int frame) const;
  [[nodiscard]] std::optional<Insertion> insert(const Json& record, int row, int frame) const;

  [[nodiscard]] int extent() const noexcept {
    return m_extent;
  }

  [[nodiscard]] static int placeCell(Json& record, int frame, int slot, int pattern, int offsetX, int offsetY);
  [[nodiscard]] static float flashOpacity(int elapsed, int duration, bool cells);

  [[nodiscard]] static std::optional<CellSource> source(const Json& record, const Action& action);
  [[nodiscard]] static bool canAddTiming(const Json& record, Kind kind, int frame);
  [[nodiscard]] static std::optional<Change> addTiming(const Json& record, Kind kind, int frame);
  [[nodiscard]] static std::optional<Change> moveTiming(const Json& record, Kind kind, int index, int frame);
  [[nodiscard]] static std::optional<Change> removeTiming(const Json& record, Kind kind, int index);
  [[nodiscard]] static std::optional<Change> move(const Json& record, const Action& action, int frame);
  [[nodiscard]] static std::optional<Change> resize(const Json& record, const Action& action, int length);
  [[nodiscard]] static std::optional<Change> reorder(const Json& record, const Action& action, int index);

private:
  std::vector<Row> m_rows;
  int m_extent{1};
};
} // namespace editor
