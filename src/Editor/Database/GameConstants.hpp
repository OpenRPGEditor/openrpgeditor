#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <memory>

namespace editor {
class DatabasePages;

class GameConstants final : public glacier::Widget {
public:
  explicit GameConstants(DatabasePages& pages);
  ~GameConstants() override;
  void refresh();
  void filter(std::string_view text, bool byName);
  void setGeometry(const glacier::Rect& bounds) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
