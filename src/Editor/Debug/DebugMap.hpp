#pragma once
#include "glacier/widgets/containers/WidgetType.hpp"

#include "glacier/widgets/core/Widget.hpp"
#include <nlohmann/json.hpp>

namespace editor {
class DebugMap final : public glacier::Widget {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "DebugMap", .category = "Debug", .baseClass = "Widget", .customRendering = true};

  explicit DebugMap(glacier::Widget* parent = nullptr);
  ~DebugMap() override;
  void setGeometry(const glacier::Rect& rect) override;
  void clear();
  void setMap(const nlohmann::json& snapshot);
  void setPassability(const nlohmann::json& snapshot);
  void setSelection(int eventId, const nlohmann::json& details);
  void selectEvent(int eventId);
  [[nodiscard]] int selectedEvent() const;
  [[nodiscard]] int mapId() const;
  [[nodiscard]] bool hasPassability() const;
  [[nodiscard]] glacier::Rect tileRect(float x, float y) const;
  bool handleEvent(const glacier::render::InputEvent& event);

  glacier::Signal<int> selectionChanged;
  glacier::Signal<int> passabilityRequested;
  glacier::Signal<std::string, nlohmann::json> valueEdited;

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
