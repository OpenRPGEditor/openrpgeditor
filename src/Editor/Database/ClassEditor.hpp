#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <memory>

namespace editor {
class DatabasePages;
class EffectList;
class EffectChoices;

class ClassEditor final : public glacier::Widget {
public:
  explicit ClassEditor(DatabasePages& pages, std::shared_ptr<EffectChoices> choices = {});
  EffectList* effects() const;
  ~ClassEditor() override;
  void refresh();
  void setRecord(std::string path);
  void setGeometry(const glacier::Rect& bounds) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
