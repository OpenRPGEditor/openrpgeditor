#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <memory>

namespace editor {
class DatabasePages;

class TroopEditor final : public glacier::Widget {
public:
  explicit TroopEditor(DatabasePages& pages);
  ~TroopEditor() override;
  void refresh();
  void setRecord(std::string path);
  void setGeometry(const glacier::Rect& bounds) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<std::string, std::string, std::string, std::string> imagePairRequested;
  void setImagePair(const std::string& first, const std::string& second);
  glacier::Signal<int> battleTestRequested;
  glacier::Signal<std::string, int> commandRequested;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
