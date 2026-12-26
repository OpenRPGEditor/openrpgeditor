#include "Editor/Project/Git/GitDialog.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Project/Git/GitDialog.ui.hpp"
#include "Editor/Project/Git/GitPatch.hpp"
#include "Editor/Project/Git/GitRepository.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include <cstddef>
#include <filesystem>
#include <string>
#include <utility>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Color;
using glacier::FocusChain;
using glacier::JsonLayout;
using glacier::Rect;
using glacier::Theme;
using glacier::tr;
using glacier::translations;
using glacier::trFormat;
using glacier::Vec2;

namespace {
template <class View>
void applySourceLines(View& view, git::GitPatch& patch) {
  if constexpr (requires { view.setLineNumbers(std::move(patch.leftLines), std::move(patch.rightLines)); }) {
    view.setLineNumbers(std::move(patch.leftLines), std::move(patch.rightLines));
  }
}

std::string failure(git::Failure error) {
  using enum git::Failure;
  switch (error) {
  case None:
    return {};
  case Unavailable:
    return tr("Git is unavailable for this project.");
  case UnsafeConfig:
    return tr("This repository requires Git configuration the editor does not run.");
  case Changed:
    return tr("The repository changed. Review the refreshed list and try again.");
  case Invalid:
    return tr("Select a file or enter a commit message.");
  case Conflict:
    return tr("Finish the pending Git operation or resolve conflicts, then refresh.");
  case Dirty:
    return tr("Commit or move local changes before pulling.");
  case Git:
    return tr("Git could not complete the operation.");
  case Limit:
    return tr("Git exceeded the output or time limit.");
  }

  return {};
}

std::string describe(char state) {
  switch (state) {
  case 'A':
    return tr("Added");
  case 'M':
    return tr("Modified");
  case 'D':
    return tr("Deleted");
  case 'T':
    return tr("Type");
  case '?':
    return tr("New");
  case 'U':
    return tr("Conflict");
  default:
    return {};
  }
}

std::string displayPath(std::string path) {
  for (auto& ch : path) {
    if (static_cast<unsigned char>(ch) < 32) {
      ch = ' ';
    }
  }

  return path;
}
} // namespace

GitDialog::GitDialog()
: Dialog(tr("Git")) {
  setOpen(false);
  m_ready = setup();
  if (!m_ready) {
    return;
  }

  m_refresh->clicked.connect([this] {
    start(Operation::Refresh);
  });
  m_changes->clicked.connect([this] {
    setHistory(false);
  });
  m_history->clicked.connect([this] {
    setHistory(true);
  });
  m_stage->clicked.connect([this] {
    start(Operation::Stage, m_paths->selectedRow());
  });
  m_unstage->clicked.connect([this] {
    start(Operation::Unstage, m_paths->selectedRow());
  });
  m_commit->clicked.connect([this] {
    start(Operation::Commit);
  });
  m_pull->clicked.connect([this] {
    confirm(Operation::Pull);
  });
  m_push->clicked.connect([this] {
    confirm(Operation::Push);
  });
  m_confirm->clicked.connect([this] {
    if (!m_controller.confirm()) {
      m_status->setText(tr("Save the open project before pulling."));
    } else {
      m_status->setText(tr("Working…"));
    }

    update();
  });

  m_cancel->clicked.connect([this] {
    m_status->setText({});
    m_controller.cancel();
    update();
  });

  m_close->clicked.connect([this] {
    reject();
  });
  m_paths->rowSelected.connect([this](int row) {
    if (!m_loading && row >= 0) {
      preview(row);
    }
  });

  m_message->textChanged.connect([this](auto) {
    update();
  });
  m_preview->setSizePolicy(glacier::SizePolicy::ignored());
  m_summary->setHeaderVisible(false);
  m_paths->setColumnsResizable(true);
  for (auto* button : {m_changes, m_history, m_stage, m_unstage}) {
    button->setSizePolicy(glacier::SizePolicy::Preferred, glacier::SizePolicy::Fixed);
  }

  for (auto* label : {m_branch, m_status}) {
    label->textChanged.connect([label](std::string_view text) {
      label->setToolTip(std::string(text));
    });
  }

  m_translation = translations().changed.connectScoped([this] {
    setTitle(tr("Git"));
    if (!m_controller.confirming()) {
      populate();
    }
  });
}

bool GitDialog::setup() {
  m_form = emplaceChild<JsonLayout>();
  FormBindings form(*m_form, "GitDialog");
  if (!form.load<glacier::generated::GitDialog>()) {
    return false;
  }

  form.bind(m_branch, "branch");
  form.bind(m_message, "message");
  form.bind(m_status, "status");
  form.bind(m_question, "question");
  form.bind(m_paths, "paths");
  form.bind(m_summary, "summary");
  form.bind(m_preview, "preview");
  form.bind(m_changes, "changes");
  form.bind(m_history, "history");
  form.bind(m_refresh, "refresh");
  form.bind(m_stage, "stage");
  form.bind(m_unstage, "unstage");
  form.bind(m_commit, "commit");
  form.bind(m_pull, "pull");
  form.bind(m_push, "push");
  form.bind(m_confirm, "confirm");
  form.bind(m_cancel, "cancel");
  form.bind(m_close, "close");
  return form.valid();
}

void GitDialog::setProject(std::filesystem::path projectRoot) {
  if (!m_ready) {
    return;
  }

  setOpen(false);
  m_controller.setProject(std::move(projectRoot));
  m_message->setText({});
  m_status->setText({});
}

bool GitDialog::open() {
  if (!m_ready || !available()) {
    return false;
  }

  m_controller.cancel();
  setOpen(true);
  populate();
  start(Operation::Refresh);
  return true;
}

void GitDialog::start(Operation operation, int row) {
  if (m_controller.start(operation, row, m_message->text())) {
    m_status->setText(tr("Working…"));
    update();
  }
}

void GitDialog::poll() {
  const auto result = m_controller.poll();
  if (!result) {
    return;
  }

  if ((!result->showing() || !*result) && isOpen()) {
    populate();
  }

  details(result->detail);
  if (!*result) {
    m_status->setText(failure(result->failure));
    update();
    return;
  }

  if (result->operation == Operation::Commit) {
    m_message->setText({});
  }

  const auto& state = m_controller.model().state();
  if (state.conflicts) {
    m_status->setText(failure(git::Failure::Conflict));
  } else {
    m_status->setText(state.changes.empty() ? tr("Working tree clean") : trFormat("Changed files: {}", state.changes.size()));
  }

  if (!result->showing() && isOpen() && m_paths->rowCount() > 0) {
    preview(m_paths->selectedRow());
  }

  update();
  if (result->operation == Operation::Pull) {
    pulled.emit();
  }
}

void GitDialog::setHistory(bool history) {
  m_controller.setHistory(history);
  populate();
  if (m_paths->rowCount() > 0) {
    preview(0);
  }
}

void GitDialog::confirm(Operation operation) {
  if (!m_controller.request(operation)) {
    return;
  }

  const auto& state = m_controller.model().state();
  const auto& url = operation == Operation::Pull ? state.fetchUrl : state.pushUrl;
  m_status->setText(trFormat("Remote: {}", displayPath(url.substr(0, url.find_first_of("?#")))));
  m_question->setText(operation == Operation::Pull ? trFormat("Fast-forward {} from {} and reload the project?", state.branch, state.remote) : trFormat("Push {} to {}?", state.branch, state.remote));
  m_question->setToolTip(std::string(m_question->text()));
  update();
}

void GitDialog::update() {
  const bool confirming = m_controller.confirming();
  const auto actions = m_controller.actions(m_paths->selectedRow(), m_message->text());
  m_paths->setEnabled(actions.enabled);
  m_changes->setEnabled(actions.enabled && m_controller.history());
  m_history->setEnabled(actions.enabled && !m_controller.history());
  m_stage->setEnabled(actions.stage);
  m_unstage->setEnabled(actions.unstage);
  m_refresh->setEnabled(actions.refresh);
  m_pull->setEnabled(actions.pull);
  m_push->setEnabled(actions.push);
  m_message->setVisible(!confirming);
  m_message->setEnabled(actions.enabled);
  m_commit->setVisible(!confirming);
  m_commit->setEnabled(actions.commit);
  m_confirm->setVisible(confirming);
  m_cancel->setVisible(confirming);
  m_question->setVisible(confirming);
}

void GitDialog::populate() {
  const auto& state = m_controller.model().state();
  m_loading = true;
  m_message->setPlaceholderText(tr("Commit message"));
  auto branch = state.branch.empty() ? trFormat("Detached HEAD {}", state.head.substr(0, 8)) : state.branch;
  if (state.tracking()) {
    branch += " → " + state.remote + "/" + state.upstream.substr(11);
  }

  m_branch->setText(std::move(branch));
  m_paths->clearRows();
  if (m_controller.history()) {
    m_graph.populate(*m_paths, state.history);
  } else {
    m_paths->setHeaders({tr("Staged"), tr("Local"), tr("Path")});
    m_paths->setColumnWidth(0, 86);
    m_paths->setColumnWidth(1, 86);
    for (const auto& file : state.changes) {
      m_paths->addRow({file.index == '?' ? std::string{} : describe(file.index), describe(file.worktree), displayPath(file.path)});
    }
  }

  details({});
  const int selected = util::clamp(m_controller.row(), 0, util::max(0, m_paths->rowCount() - 1));
  m_paths->setSelectedRow(m_paths->rowCount() > 0 ? selected : -1);
  m_loading = false;
  update();
}

void GitDialog::preview(int row) {
  if (row < 0 || busy() || m_controller.confirming()) {
    return;
  }

  start(m_controller.history() ? Operation::History : Operation::Diff, row);
}

void GitDialog::details(std::string_view text) {
  const auto& state = m_controller.model().state();
  const int row = m_paths->selectedRow();
  const auto* change = !m_controller.history() && row >= 0 && std::cmp_less(row, state.changes.size()) ? &state.changes.at(static_cast<std::size_t>(row)) : nullptr;
  const bool both = change != nullptr && change->staged() && change->unstaged();
  auto patch = both ? git::GitPatch::parse(text, tr("Staged"), tr("Unstaged")) : git::GitPatch::parse(text);
  m_summary->clearRows();
  m_summary->setHeaders({tr("Commit details")});
  std::string_view summary = patch.summary;
  while (!summary.empty()) {
    const auto newline = summary.find('\n');
    const auto line = summary.substr(0, newline);
    if (!line.empty()) {
      m_summary->addRow({std::string(line)});
    }

    summary.remove_prefix(newline == std::string_view::npos ? summary.size() : newline + 1);
  }

  m_summary->setVisible(m_summary->rowCount() > 0);
  m_preview->setHeaders(tr("Before"), tr("After"));
  m_preview->setJsonHighlighting(change != nullptr ? change->path.ends_with(".json") : text.contains(".json\n"));
  m_preview->setTexts(patch.left, patch.right);
  applySourceLines(*m_preview, patch);
}

void GitDialog::layout(Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {1140, 652});
  m_form->setGeometry(contentsRect().inset({12, 8, 12, 10}));
}

void GitDialog::handle(render::Renderer&, const render::InputEvent& event, Rect area) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (handleMove(event, area)) {
    layout(area);
    return;
  }

  if (event.type == KeyEscape) {
    if (m_controller.confirming()) {
      m_status->setText({});
      m_controller.cancel();
      update();
      layout(area);
    } else {
      reject();
    }

    return;
  }

  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
  }

  if (m_preview->handleEvent(event)) {
    return;
  }

  for (auto* table : {m_paths, m_summary}) {
    if (!table->isVisible() || !table->isEnabled()) {
      continue;
    }

    if (table->handleScrollBarEvent(event)) {
      return;
    }

    if (event.type == MouseMove) {
      table->handleMouseMove(point);
    }

    if (event.type == MouseWheel && table->handleWheel(event.y, m_pointer)) {
      return;
    }

    if (event.type == MouseDown && event.button == 1 && table->geometry().contains(point)) {
      FocusChain(*m_form).handleEvent(event);
      table->handleClick(point, event.clicks);
      return;
    }
  }

  const bool confirming = m_controller.confirming();
  m_form->handleEvent(event);
  if (confirming != m_controller.confirming()) {
    // Several queued events can arrive before the next frame. Confirm
    // and Cancel only receive input in their freshly laid out positions.
    layout(area);
  }
}

void GitDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen()) {
    return;
  }

  renderer.drawRectFilled(renderer.currentClipRect(), Color::fromHex(0, .38f));
  Dialog::render(renderer, theme);
  if (m_controller.history()) {
    m_graph.paint(renderer, theme, *m_paths, m_controller.model().state().history);
  }
}
} // namespace editor
