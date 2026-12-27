#include "Editor/App/Managers/DownloadDialog.hpp"
#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadView.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"

namespace editor {
DownloadDialog::DownloadDialog(DownloadManager& manager)
: Dialog(glacier::tr("NW.js Downloads"))
, m_view(emplaceChild<DownloadView>(manager, true)) {
  setOpen(false);
  m_view->closeRequested.connect([this] {
    reject();
  });
  finished.connect([this](glacier::DialogCode) {
    m_view->resetInput();
  });
}

bool DownloadDialog::open() {
  if (isOpen() || !m_view->ready()) {
    return false;
  }

  setTitle(glacier::tr("NW.js Downloads"));
  m_view->resetInput();
  setOpen(true);
  return true;
}

void DownloadDialog::poll() {
  if (!isOpen()) {
    return;
  }

  m_view->poll();
}

void DownloadDialog::layout(glacier::Rect area) {
  if (isOpen()) {
    layoutIn(area, {.width = 640, .height = 410});
    m_view->setGeometry(contentsRect().inset({.left = 12, .top = 10, .right = 12, .bottom = 10}));
  }
}

void DownloadDialog::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area) {
  if (!isOpen() || m_view->intercept(renderer, event, *m_view)) {
    return;
  }

  if (handleMove(event, area)) {
    layout(area);
  } else if (event.type == glacier::render::InputEventType::KeyEscape) {
    reject();
  } else {
    m_view->dispatch(event);
  }
}

void DownloadDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (isOpen()) {
    renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38F));
    Dialog::render(renderer, theme);
    m_view->renderPopups(renderer, theme);
  }
}
} // namespace editor
