#pragma once
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <memory>
#include <nlohmann/json.hpp>

namespace editor {
class DebugState final : public glacier::Widget {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "DebugState", .category = "Debug", .baseClass = "Widget", .customRendering = false};

  DebugState();
  ~DebugState() override;
  void setDump(const nlohmann::json& dump);
  void setLive(bool live);
  void poll();
  bool handleEvent(const glacier::render::InputEvent& event);
  void setGeometry(const glacier::Rect& area) override;

  glacier::Signal<> refreshRequested;
  glacier::Signal<std::string, nlohmann::json> valueEdited;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
