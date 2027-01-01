#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

class SearchResult;

namespace editor {
namespace record {
class RecordCommands;
} // namespace record

class DatabasePages;

class TroopEditor final : public glacier::Widget {
public:
  using ActorNames = std::function<std::map<int, std::string>()>;

  explicit TroopEditor(DatabasePages& pages, ActorNames names = {});
  ~TroopEditor() override;
  [[nodiscard]] std::vector<std::string> memberNames() const;
  void refresh();
  [[nodiscard]] bool selectReference(const SearchResult& result);
  void setRecord(std::string path);
  void setGeometry(const glacier::Rect& bounds) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<std::string, std::string, std::string, std::string> imagePairRequested;
  void setImagePair(const std::string& first, const std::string& second);
  glacier::Signal<int> battleTestRequested;
  glacier::Signal<std::string, int, bool> commandRequested;
  [[nodiscard]] record::RecordCommands* commandList() const;

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};
} // namespace editor
