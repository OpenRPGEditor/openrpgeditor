#include "Editor/App/PackageDialog.hpp"
#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/PackageController.hpp"
#include "Editor/App/PackageFrame.ui.hpp"
#include "Editor/App/PackageGeneral.ui.hpp"
#include "Editor/App/PackageRuntime.ui.hpp"
#include "Editor/App/PackageWindow.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {

PackageDialog::PackageDialog()
: glacier::Dialog(glacier::tr("Package Settings"))
, m_frame(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings frame(*m_frame, "PackageFrame");
  if (!frame.load<glacier::generated::PACKAGE_FRAME>()) {
    return;
  }

  frame.bind(m_tabs, "tabs");
  frame.bind(m_status, "status");
  frame.bind(m_buttonRow, "footer");
  auto& [saveButton, cancelButton, applyButton] = m_buttons;
  frame.bind(saveButton, "save");
  frame.bind(cancelButton, "cancel");
  frame.bind(applyButton, "apply");
  if (!frame.valid()) {
    return;
  }

  m_json.setLanguage({.name = "JSON", .quotes = "\"", .keywords = {"true", "false", "null"}});
  FormBindings general(m_forms.at(0), "PackageGeneral");
  FormBindings window(m_forms.at(1), "PackageWindow");
  FormBindings runtime(m_forms.at(2), "PackageRuntime");
  if (!general.load<glacier::generated::PACKAGE_GENERAL>() || !window.load<glacier::generated::PACKAGE_WINDOW>() || !runtime.load<glacier::generated::PACKAGE_RUNTIME>()) {
    return;
  }

  // A missing input in an external form must never look like a request to
  // erase an optional manifest key during the next tab change or save.
  const std::array pages{&general, &window, &runtime};
  std::vector<std::pair<glacier::LineEdit*, std::string>> placeholders;
  for (const auto& field : PackageController::FIELDS) {
    auto& page = *pages.at(field.page);
    if (field.kind == PackageController::Kind::Toggle) {
      glacier::CheckBox* toggle{};
      page.bind(toggle, field.key);
    } else {
      glacier::LineEdit* input{};
      page.bind(input, field.key);
      if (input != nullptr && !input->placeholderText().empty()) {
        placeholders.emplace_back(input, input->placeholderText());
      }
    }
  }

  if (!general.valid() || !window.valid() || !runtime.valid()) {
    return;
  }

  for (auto& form : m_forms) {
    m_tabs->addTab(&form, {});
  }

  m_tabs->addTab(&m_json, {});

  auto retranslate = [this, placeholders = std::move(placeholders)] {
    setTitle(glacier::tr("Package Settings"));
    m_tabs->setTabText(0, glacier::tr("General"));
    m_tabs->setTabText(1, glacier::tr("Window"));
    m_tabs->setTabText(2, glacier::tr("Runtime"));
    m_tabs->setTabText(JSON_PAGE, glacier::tr("JSON"));
    for (const auto& [input, source] : placeholders) {
      input->setPlaceholderText(glacier::tr(source));
    }
  };

  retranslate();
  m_translationChange = glacier::translations().changed.connectScoped(std::move(retranslate));
  saveButton->clicked.connect([this] {
    save(true);
  });

  cancelButton->clicked.connect([this] {
    reject();
  });

  applyButton->clicked.connect([this] {
    save(false);
  });

  m_ready = true;
}

bool PackageDialog::open(const std::filesystem::path& project, int page) {
  if (!m_ready || isOpen() || !m_controller.open(project)) {
    return false;
  }

  m_footer.refresh();
  for (auto* button : m_buttons) {
    button->setHovered(false);
    button->setPressed(false);
  }

  m_tabs->setCurrentIndex(m_controller.needsRepair() ? JSON_PAGE : page);
  populate();
  m_status->setText(m_controller.needsRepair() ? glacier::tr(m_controller.error()) : "package.json");
  setOpen(true);
  return true;
}

void PackageDialog::populate() {
  for (std::size_t index = 0; index < PackageController::FIELDS.size(); ++index) {
    const auto& field = PackageController::FIELDS.at(index);
    m_forms.at(field.page).setValue(field.key, m_controller.values().at(index));
  }

  m_json.setText(m_controller.json());
}

PackageController::Values PackageDialog::values() const {
  PackageController::Values result;
  for (std::size_t index = 0; index < PackageController::FIELDS.size(); ++index) {
    const auto& field = PackageController::FIELDS.at(index);
    result.at(index) = m_forms.at(field.page).value(field.key);
  }

  return result;
}

bool PackageDialog::collect() {
  const bool valid = m_tabs->currentIndex() == JSON_PAGE ? m_controller.editJson(m_json.text()) : m_controller.editFields(values());
  if (!valid) {
    m_status->setText(m_controller.error());
  }

  return valid;
}

void PackageDialog::switchPage(int page) {
  if (page == m_tabs->currentIndex() || !collect()) {
    return;
  }

  m_tabs->setCurrentIndex(page);
  populate();
  m_status->setText("package.json");
}

void PackageDialog::save(bool close) {
  if (!collect()) {
    return;
  }

  if (!m_controller.save()) {
    m_status->setText(m_controller.error());
    return;
  }

  if (close) {
    accept();
  } else {
    populate();
    m_status->setText(glacier::tr("Saved package.json"));
  }
}

void PackageDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  using enum glacier::render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (handleMove(event, viewport)) {
    return;
  }

  if (event.type == KeyTab && event.control) {
    const int count = m_tabs->count();
    switchPage((m_tabs->currentIndex() + count + (event.shift ? -1 : 1)) % count);
    return;
  }

  const glacier::Vec2 pos{.x = event.x, .y = event.y};
  for (auto* button : m_buttons) {
    if (handleButton(*button, event)) {
      return;
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    if (const int page = m_tabs->tabAt(pos); page >= 0) {
      switchPage(page);
      return;
    }
  }

  const int page = m_tabs->currentIndex();
  if (page == JSON_PAGE) {
    m_json.handleEvent(event);
  } else {
    m_forms.at(static_cast<std::size_t>(page)).handleEvent(event);
  }
}

bool PackageDialog::modified() const {
  return m_tabs->currentIndex() == JSON_PAGE ? m_controller.modified(m_json.text()) : m_controller.modified(values());
}

void PackageDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  layoutIn(viewport, {.width = 680, .height = 442});
  m_frame->setGeometry(contentsRect().inset(glacier::Margins::uniform(12)));
  m_footer.layout(m_buttonRow->geometry(), m_buttons);
  // The tab pages are owned by this dialog outside the frame's widget tree.
  if (auto* page = m_tabs->page(m_tabs->currentIndex())) {
    page->setLayoutDirection(m_tabs->layoutDirection());
  }

  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this, modified());
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
