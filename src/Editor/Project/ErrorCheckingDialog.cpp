#include "Editor/Project/ErrorCheckingDialog.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Project/ErrorCheckingController.hpp"
#include "Editor/Project/ErrorCheckingDialog.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <cstddef>
#include <string>
#include <utility>

namespace editor {
namespace render = glacier::render;
using glacier::tr;
using glacier::trFormat;

ErrorCheckingDialog::ErrorCheckingDialog()
: Dialog(tr("Error Checking"))
, m_ready(setup()) {
  setOpen(false);
  if (!m_ready) {
    return;
  }

  m_tabs->addTab(tr("Overview"));
  m_tabs->addTab(tr("Filenames"));
  m_tabs->addTab(tr("Extensions"));
  m_tabs->currentChanged.connect([this](int index) {
    showPage(index);
  });
  m_review->clicked.connect([this] {
    m_tabs->setCurrentIndex(1);
  });
  m_candidates->setColumnsResizable(true);
  m_candidates->rowSelected.connect([this](int) {
    updateRegistration();
  });
  m_toggle->clicked.connect([this] {
    rememberSelection();
    ErrorCheckingController::toggleRegistration(m_check, m_candidates->selectedRow());
    refresh();
  });
  m_scanPlugins->clicked.connect([this] {
    rememberSelection();
    m_check.scanPlugins();
    updateActions();
  });

  m_issues->setColumnsResizable(true);
  m_issues->rowSelected.connect([this](int) {
    selectIssue();
  });
  m_replacement->textChanged.connect([this](auto) {
    updateActions();
  });
  m_previous->clicked.connect([this] {
    m_issues->setSelectedRow(m_issues->selectedRow() - 1);
  });
  m_next->clicked.connect([this] {
    m_issues->setSelectedRow(m_issues->selectedRow() + 1);
  });
  m_apply->clicked.connect([this] {
    apply();
  });
  m_rescan->clicked.connect([this] {
    rememberSelection();
    m_check.rescan();
    refresh();
  });

  m_close->clicked.connect([this] {
    close();
  });
  m_translation = glacier::translations().changed.connectScoped([this] {
    setTitle(tr("Error Checking"));
    m_tabs->setTabText(0, tr("Overview"));
    m_tabs->setTabText(1, tr("Filenames"));
    m_tabs->setTabText(2, tr("Extensions"));
    if (isOpen()) {
      rememberSelection();
      refresh();
    }
  });
}

bool ErrorCheckingDialog::setup() {
  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings form(*m_form, "ErrorCheckingDialog");
  if (!form.load<glacier::generated::ERROR_CHECKING_DIALOG>()) {
    return false;
  }

  form.bind(m_tabs, "tabs");
  form.bind(m_overview, "overview");
  form.bind(m_filenames, "filenames");
  form.bind(m_extensions, "extensions");
  form.bind(m_candidates, "candidates");
  form.bind(m_scanPlugins, "scanPlugins");
  form.bind(m_toggle, "toggleRegistration");
  form.bind(m_total, "total");
  form.bind(m_editable, "editable");
  form.bind(m_manual, "manual");
  form.bind(m_review, "showFilenames");
  form.bind(m_issues, "issues");
  form.bind(m_detail, "detail");
  form.bind(m_replacement, "replacement");
  form.bind(m_apply, "apply");
  form.bind(m_rescan, "rescan");
  form.bind(m_status, "status");
  form.bind(m_previous, "previous");
  form.bind(m_next, "next");
  form.bind(m_close, "close");
  return form.valid();
}

bool ErrorCheckingDialog::open() {
  if (!m_ready) {
    return false;
  }

  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_controller.reset();
  m_tabs->setCurrentIndex(0);
  m_issues->setSelectedRow(-1);
  m_candidates->setSelectedRow(-1);
  setOpen(true);
  showPage(0);
  refresh();
  return true;
}

void ErrorCheckingDialog::poll() {
  if (m_check.update() && isOpen() && m_ready) {
    refresh();
  }
}

void ErrorCheckingDialog::showPage(int index) {
  const bool filenames = index == 1;
  const bool extensions = index == 2;
  m_overview->setVisible(index == 0);
  m_extensions->setVisible(extensions);
  m_scanPlugins->setVisible(extensions);
  m_rescan->setVisible(!extensions);
  m_filenames->setVisible(filenames);
  m_previous->setVisible(filenames);
  m_next->setVisible(filenames);
}

void ErrorCheckingDialog::refresh() {
  refreshCandidates();
  const auto selection = m_controller.restore(m_check, m_issues->selectedRow());
  m_issues->clearRows();
  m_issues->setColumnsResizable(true);
  m_issues->setHeaders({tr("File"), tr("Field"), tr("Current reference"), tr("Suggested spelling"), tr("Status")});
  std::size_t editable{};
  const auto& issues = m_check.issues();
  for (const auto& issue : issues) {
    m_issues->addRow({issue.file, issue.pointer, issue.current, issue.suggested, tr(issue.message)});
    if (issue.editable) {
      ++editable;
    }
  }

  m_total->setText(m_check.busy() ? tr("Checking filenames…") : trFormat("Issues found: {}", issues.size()));
  m_editable->setText(trFormat("Available fixes: {}", editable));
  m_manual->setText(trFormat("Require manual review: {}", issues.size() - editable));
  m_issues->setSelectedRow(selection.row);
  selectIssue();
  if (selection.draft) {
    m_replacement->setText(*selection.draft);
  }
}

void ErrorCheckingDialog::refreshCandidates() {
  const int row = m_candidates->selectedRow();
  m_candidates->clearRows();
  m_candidates->setHeaders({tr("Plugin"), tr("Extension"), tr("Registered")});
  for (const auto& candidate : m_check.candidates()) {
    m_candidates->addRow({candidate.plugin, candidate.extension, m_check.registered(candidate.extension) ? tr("Yes") : tr("No")});
  }

  if (m_candidates->rowCount() > 0) {
    m_candidates->setSelectedRow(glacier::util::clamp(row, 0, m_candidates->rowCount() - 1));
  }
}

void ErrorCheckingDialog::updateRegistration() {
  const int row = m_candidates->selectedRow();
  const auto& entries = m_check.candidates();
  const bool selected = row >= 0 && std::cmp_less(row, entries.size());
  const bool registered = selected && m_check.registered(entries.at(static_cast<std::size_t>(row)).extension);
  m_toggle->setText(registered ? tr("Unregister extension") : tr("Register extension"));
  m_toggle->setEnabled(selected && !m_check.busy() && m_check.canRegister(entries.at(static_cast<std::size_t>(row)).extension));
}

void ErrorCheckingDialog::rememberSelection() {
  m_controller.remember(m_check, m_issues->selectedRow(), m_replacement->text());
}

void ErrorCheckingDialog::selectIssue() {
  const int row = m_issues->selectedRow();
  const auto& issues = m_check.issues();
  if (row >= 0 && std::cmp_less(row, issues.size())) {
    const auto& issue = issues.at(static_cast<std::size_t>(row));
    m_replacement->setText(issue.editable ? issue.suggested : std::string{});
    m_detail->setText(issue.rename ? trFormat("Rename {} to {}", issue.current, issue.suggested) : trFormat("{}  ·  {}  ·  {}", issue.file, issue.pointer, tr(issue.message)));
  } else {
    m_replacement->setText({});
    m_detail->setText(tr(m_check.status()));
  }

  m_detail->setToolTip(std::string(m_detail->text()));
  updateActions();
}

void ErrorCheckingDialog::updateActions() {
  const bool idle = !m_check.busy();
  const int row = m_issues->selectedRow();
  const auto& issues = m_check.issues();
  const bool selected = idle && row >= 0 && std::cmp_less(row, issues.size());
  const auto index = static_cast<std::size_t>(row);
  const bool editable = selected && issues.at(index).editable;
  const auto replacement = m_replacement->text();
  const bool rename = selected && issues.at(index).rename;
  m_replacement->setEnabled(editable && !rename);
  m_apply->setText(rename ? tr("Rename file") : tr("Apply selected"));
  m_apply->setEnabled(editable && !replacement.empty() && replacement != issues.at(index).current);
  m_previous->setEnabled(selected && row > 0);
  m_next->setEnabled(selected && index + 1 < issues.size());
  m_rescan->setEnabled(idle);
  m_scanPlugins->setEnabled(idle);
  m_candidates->setEnabled(idle);
  updateRegistration();
  m_issues->setEnabled(idle);
  m_status->setText(tr(m_check.status()));
  m_status->setToolTip(tr(m_check.status()));
}

void ErrorCheckingDialog::apply() {
  if (!m_apply->isEnabled()) {
    return;
  }

  if (m_check.apply(static_cast<std::size_t>(m_issues->selectedRow()), m_replacement->text())) {
    refresh();
  } else {
    updateActions();
  }
}

void ErrorCheckingDialog::layout(glacier::Rect area) {
  if (isOpen()) {
    layoutIn(area, {.width = 1080, .height = 600});
    m_form->setGeometry(contentsRect().inset({.left = 12, .top = 8, .right = 12, .bottom = 10}));
  }
}

void ErrorCheckingDialog::handle([[maybe_unused]] render::Renderer& renderer, const render::InputEvent& event, glacier::Rect area) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (handleMove(event, area)) {
    layout(area);
    return;
  }

  if (event.type == KeyEscape) {
    close();
    return;
  }

  if (event.type == KeyTab && event.control) {
    m_form->handleEvent({.type = FocusLost});
    const int count = m_tabs->count();
    m_tabs->setCurrentIndex((m_tabs->currentIndex() + (event.shift ? count - 1 : 1)) % count);
    m_tabs->setFocused(true);
    layout(area);
    return;
  }

  const glacier::Vec2 point{.x = event.x, .y = event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
  }

  if (event.type == MouseDown && m_tabs->geometry().contains(point)) {
    glacier::FocusChain(*m_form).handleEvent(event);
  }

  if (m_tabs->handleEvent(event)) {
    layout(area);
    return;
  }

  const int page = m_tabs->currentIndex();
  auto* table = page == 1 ? m_issues : m_candidates;
  if (page != 0 && table->isEnabled()) {
    if (table->handleScrollBarEvent(event)) {
      return;
    }

    if (event.type == MouseMove) {
      table->handleMouseMove(point);
    } else if (event.type == MouseLeave || event.type == FocusLost) {
      table->clearHover();
    }

    if (event.type == MouseWheel && table->handleWheel(event.y, m_pointer)) {
      return;
    }

    if (event.type == MouseDown && event.button == 1 && table->geometry().contains(point)) {
      glacier::FocusChain(*m_form).handleEvent(event);
      table->handleClick(point, event.clicks);
      return;
    }

    if (page == 1 && event.type == KeyEnter && m_replacement->isFocused()) {
      apply();
      return;
    }
  }

  m_form->handleEvent(event);
  if (page != m_tabs->currentIndex()) {
    layout(area);
  }
}

void ErrorCheckingDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (isOpen()) {
    renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38F));
    Dialog::render(renderer, theme);
  }
}
} // namespace editor
