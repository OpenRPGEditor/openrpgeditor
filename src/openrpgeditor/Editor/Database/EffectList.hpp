#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <filesystem>
#include <nlohmann/json.hpp>

namespace editor {
class EffectList final : public glacier::Widget {
public:
  EffectList();
  ~EffectList() override;
  void setProject(const std::filesystem::path& dataDirectory, const nlohmann::ordered_json* events = nullptr);
  void setEntries(bool traits, const nlohmann::ordered_json& entries);
  [[nodiscard]] bool isEditing() const;
  void poll();
  bool handle(glacier::render::Renderer&, const glacier::render::InputEvent&, glacier::Vec2 cursor);
  void renderOverlay(glacier::render::Renderer&, const glacier::Theme&);
  void setGeometry(const glacier::Rect& rect) override;
  [[nodiscard]] glacier::Size sizeHint() const override { return {350, 190}; }
  [[nodiscard]] std::string_view styleType() const noexcept override { return "EffectList"; }
  glacier::Signal<nlohmann::ordered_json> changed;

protected:
  void paint(glacier::render::Renderer&, const glacier::Theme&) override;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
