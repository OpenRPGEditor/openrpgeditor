#include "Editor/App/Managers/DownloadDialog.hpp"

#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadTransport.hpp"
#include "Editor/App/Managers/DownloadView.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <chrono>
#include <cstdio> // IWYU pragma: keep
#include <filesystem>
#include <print>
#include <stop_token>
#include <system_error>
#include <thread>

namespace {
namespace fs = std::filesystem;
namespace render = glacier::render;
namespace download = editor::download;

#define CHECK(condition)                                                                                                                                                                               \
  if (const bool passed = static_cast<bool>(condition); !passed) {                                                                                                                                     \
    std::println(stderr, "{} failed at line {} ({})", __FILE__, __LINE__, #condition);                                                                                                                 \
    return false;                                                                                                                                                                                      \
  }

constexpr glacier::Rect AREA{.width = 1024, .height = 768};

bool check(const char* program) {
  using enum render::InputEventType;
  std::error_code error;
  const auto executable = fs::absolute(program, error);
  CHECK(!error);
  editor::DownloadManager queue(
      executable.parent_path(),
      [](const download::Package&, const fs::path&, const std::stop_token&, const download::Report& report) {
        report({.phase = download::Phase::Downloading, .received = 200, .total = 200});
        return download::Result{.phase = download::Phase::Installed, .error = {}};
      },
      [](const std::stop_token&) {
        download::Catalog catalog;
        catalog.packages = {
            {.version = "0.121.0", .platform = download::Platform::Linux, .architecture = download::Architecture::X64, .edition = download::Edition::SDK},
            {.version = "0.121.0", .platform = download::Platform::Windows, .architecture = download::Architecture::X64, .edition = download::Edition::SDK},
            {.version = "0.121.0", .platform = download::Platform::Linux, .architecture = download::Architecture::Arm64, .edition = download::Edition::SDK},
            {.version = "0.120.0", .platform = download::Platform::Linux, .architecture = download::Architecture::X64, .edition = download::Edition::SDK},
            {.version = "0.120.0", .platform = download::Platform::Linux, .architecture = download::Architecture::X64, .edition = download::Edition::Runtime},
        };
        return catalog;
      });

  render::RendererConfig config;
  config.backend = render::BackendType::Null;
  render::Renderer renderer(config);

  editor::DownloadView embedded(queue);
  editor::DownloadDialog standalone(queue);
  CHECK(embedded.ready() && standalone.open() && !standalone.open());
  embedded.setGeometry(AREA);
  standalone.layout(AREA);
  auto* lookup = dynamic_cast<glacier::PushButton*>(embedded.findChild("downloadCheck"));
  auto* releases = dynamic_cast<glacier::ComboBox*>(embedded.findChild("downloadReleases"));
  auto* version = dynamic_cast<glacier::LineEdit*>(embedded.findChild("downloadVersion"));
  auto* platform = dynamic_cast<glacier::ComboBox*>(embedded.findChild("downloadPlatform"));
  auto* arch = dynamic_cast<glacier::ComboBox*>(embedded.findChild("downloadArch"));
  auto* edition = dynamic_cast<glacier::ComboBox*>(embedded.findChild("downloadEdition"));
  auto* start = dynamic_cast<glacier::PushButton*>(embedded.findChild("downloadStart"));
  const auto* list = dynamic_cast<glacier::TableView*>(embedded.findChild("downloads"));
  const auto* close = dynamic_cast<glacier::PushButton*>(embedded.findChild("downloadClose"));
  const auto* other = dynamic_cast<glacier::TableView*>(standalone.findChild("downloads"));
  auto* stop = dynamic_cast<glacier::PushButton*>(standalone.findChild("downloadCancel"));
  auto* retry = dynamic_cast<glacier::PushButton*>(standalone.findChild("downloadRetry"));
  auto* clear = dynamic_cast<glacier::PushButton*>(standalone.findChild("downloadRemove"));
  auto* dismiss = dynamic_cast<glacier::PushButton*>(standalone.findChild("downloadClose"));
  const auto* progress = dynamic_cast<glacier::ProgressBar*>(standalone.findChild("downloadProgress"));
  CHECK(lookup && releases && version && platform && arch && edition && start && list && close && other && stop && retry && clear && dismiss && progress);
  CHECK(!close->isVisible() && dismiss->isVisible() && !start->isEnabled());
  CHECK(list->geometry().height > 44 && other->geometry().height > 44 && start->geometry().bottom() <= list->geometry().y);
  CHECK(!queue.busy() && queue.entries().empty());
  version->setText("../v0.120.0");
  CHECK(!start->isEnabled());
  platform->setCurrentIndex(0);
  arch->setCurrentIndex(0);
  CHECK(lookup->isVisible() && !releases->isVisible() && queue.catalog().packages.empty());
  lookup->click();
  CHECK(queue.refreshing() && queue.entries().empty());
  const auto timeout = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (queue.refreshing() && std::chrono::steady_clock::now() < timeout) {
    queue.poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  embedded.poll();
  CHECK(!queue.busy() && queue.entries().empty() && releases->isVisible());
  CHECK(releases->items().size() == 3 && releases->items().at(1) == "0.121.0" && releases->items().at(2) == "0.120.0");
  CHECK(version->text() == "../v0.120.0" && !start->isEnabled());
  releases->setCurrentIndex(2);
  CHECK(version->text() == "0.120.0" && start->isEnabled() && queue.entries().empty());
  version->setText("v0.120.0");
  CHECK(start->isEnabled() && !queue.busy());
  const auto button = start->geometry();
  const auto left = button.x + (button.width / 2);
  const auto top = button.y + (button.height / 2);
  embedded.dispatch({.type = MouseDown, .x = left, .y = top, .button = 1});
  embedded.dispatch({.type = MouseUp, .x = 0, .y = 0, .button = 1});
  CHECK(queue.entries().empty());
  embedded.dispatch({.type = MouseDown, .x = left, .y = top, .button = 1});
  embedded.dispatch({.type = MouseUp, .x = left, .y = top, .button = 1});
  CHECK(queue.entries().size() == 1 && queue.entries().front().package.edition == download::Edition::SDK);
  CHECK(queue.entries().front().package.version == "0.120.0" && queue.busy());
  standalone.poll();
  CHECK(other->rowCount() == 1 && other->selectedRow() == 0 && stop->isEnabled());
  edition->setCurrentIndex(0);
  CHECK(releases->items().size() == 2 && releases->currentIndex() == 1 && version->text() == "v0.120.0");
  start->click();
  CHECK(list->rowCount() == 2 && list->selectedRow() == 1);
  standalone.poll();
  CHECK(other->rowCount() == 2 && other->selectedRow() == 0);
  stop->click();
  CHECK(retry->isEnabled() && clear->isEnabled() && !stop->isEnabled());
  retry->click();
  CHECK(stop->isEnabled() && !clear->isEnabled());
  stop->click();
  clear->click();
  embedded.poll();
  CHECK(list->rowCount() == 1 && list->selectedRow() == 0 && queue.entries().front().package.edition == download::Edition::Runtime);
  dismiss->click();
  CHECK(!standalone.isOpen() && queue.busy());
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (queue.busy() && std::chrono::steady_clock::now() < end) {
    queue.poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  embedded.poll();
  CHECK(!queue.busy() && queue.installations() == 1);
  CHECK(standalone.open() && progress->value() == 100 && !retry->isEnabled() && clear->isEnabled());
  clear->click();
  CHECK(queue.entries().empty() && queue.installations() == 1);

  standalone.handle(renderer, {.type = KeyEscape}, AREA);
  CHECK(!standalone.isOpen());
  return true;
}
} // namespace

int main(int argc, char* const* argv) {
  return argc == 1 && check(argv[0]) ? 0 : 1;
}
