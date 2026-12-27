#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <array>
#include <memory>

namespace editor {
class DatabasePages;
class ImagePicker;

class SystemRecords final : public glacier::Widget {
public:
  explicit SystemRecords(DatabasePages& pages);
  ~SystemRecords() override;
  void refresh();
  [[nodiscard]] ImagePicker* activeImage() const;
  void filter(std::string_view text, bool byName);
  void setGeometry(const glacier::Rect& bounds) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<std::string, std::string, std::string, std::string> imagePairRequested;
  glacier::Signal<std::array<int, 3>> toneRequested;
  [[nodiscard]] bool setWindowTone(const std::array<int, 3>& tone);
  void setImagePair(const std::string& first, const std::string& second);

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
