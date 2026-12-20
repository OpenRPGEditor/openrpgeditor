#pragma once

#include "Editor/App/NoticeDialog.hpp"
#include "Utils/AtomicFile.hpp"

#include <chrono>
#include <thread>

namespace editor {
inline bool offerProjectRecovery(glacier::render::Renderer& renderer, const glacier::Theme& theme, const std::filesystem::path& project) {
  namespace fs = std::filesystem;
  using namespace glacier;
  std::error_code error;
  const auto root = fs::is_directory(project, error) ? project : project.parent_path();
  for (const auto& directory : {root, root / "data"}) {
    if (fs::is_symlink(directory, error) || error)
      continue;
    for (const auto& pending : rpgm::findPendingSaves(directory)) {
      if (pending.destination.extension() != ".json")
        continue;
      if (directory == root && pending.destination.filename() != "package.json")
        continue;
      const auto name = pending.destination.filename().u8string();
      bool success = true;
      NoticeDialog prompt;
      prompt.askToRecover(std::string(name.begin(), name.end()), [&] { success = rpgm::recoverSave(pending); }, [&] { success = rpgm::discardSave(pending); });
      while (prompt.isOpen()) {
        if (!renderer.window().isOpen())
          return false;
        const auto metrics = renderer.window().displayMetrics();
        const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
        renderer.beginFrame(theme);
        prompt.render(renderer, theme);
        renderer.endFrame();
        render::InputEvent event;
        while (prompt.isOpen() && renderer.window().pollEvent(event)) {
          if (event.type == render::InputEventType::Quit)
            return false;
          prompt.handle(event, viewport);
        }
        if (prompt.isOpen())
          std::this_thread::sleep_for(std::chrono::milliseconds(16));
      }
      if (!success)
        return false;
    }
  }
  return true;
}
} // namespace editor
