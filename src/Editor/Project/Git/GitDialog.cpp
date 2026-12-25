#include "Editor/Project/Git/GitDialog.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Project/Git/GitDialog.ui.hpp"
#include <algorithm>

namespace editor {
namespace {
std::string failure(git::Failure error) {
  using enum git::Failure;
  switch (error) {
  case None:
    return {};
  case Unavailable:
    return glacier::tr("Git is unavailable for this project.");
  case UnsafeConfig:
    return glacier::tr("This repository requires Git configuration the editor does not run.");
  case Changed:
    return glacier::tr("The repository changed. Review the refreshed list and try again.");
  case Invalid:
    return glacier::tr("Select a file or enter a commit message.");
  case Conflict:
    return glacier::tr("Finish the pending Git operation or resolve conflicts, then refresh.");
  case Dirty:
    return glacier::tr("Commit or move local changes before pulling.");
  case Git:
    return glacier::tr("Git could not complete the operation.");
  case Limit:
    return glacier::tr("Git exceeded the output or time limit.");
  }

  return {};
}

std::string describe(char state) {
  switch (state) {
  case 'A':
    return glacier::tr("Added");
  case 'M':
    return glacier::tr("Modified");
  case 'D':
    return glacier::tr("Deleted");
  case 'T':
    return glacier::tr("Type");
  case '?':
    return glacier::tr("New");
  case 'U':
    return glacier::tr("Conflict");
  default:
    return {};
  }
}

std::string displayPath(std::string path) {
  for (auto& c : path) {
    if (static_cast<unsigned char>(c) < 32) {
      c = ' ';
    }
  }

  return path;
}
} // namespace

GitDialog::GitDialog()
: glacier::Dialog(glacier::tr("Git")) {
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
    if (!m_confirming) {
      return;
    }

    const auto operation = *m_confirming;
    m_confirming.reset();
    if (operation == Operation::Pull && (!m_canPull || !m_canPull())) {
      m_status->setText(glacier::tr("Save the open project before pulling."));
      update();
      return;
    }

    start(operation);
  });

  m_cancel->clicked.connect([this] {
    m_status->setText({});
    m_confirming.reset();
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

  m_paths->setColumnsResizable(true);
  m_translation = glacier::translations().changed.connectScoped([this] {
    setTitle(glacier::tr("Git"));
    if (!m_confirming) {
      populate();
    }
  });
}

bool GitDialog::setup() {
  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings form(*m_form, "GitDialog");
  if (!form.load<glacier::generated::GitDialog>()) {
    return false;
  }

  form.bind(m_branch, "branch");
  form.bind(m_message, "message");
  form.bind(m_status, "status");
  form.bind(m_question, "question");
  form.bind(m_paths, "paths");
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
  m_state = {};
  m_root = std::move(projectRoot);
  m_discover = true;
  m_showHistory = false;
  m_selected = 0;
  m_confirming.reset();
  m_message->setText({});
  m_status->setText({});
  if (m_worker.joinable()) {
    m_worker.request_stop();
  }

  poll();
}

bool GitDialog::open() {
  if (!m_ready || !available()) {
    return false;
  }

  m_confirming.reset();
  setOpen(true);
  populate();
  start(Operation::Refresh);
  return true;
}

void GitDialog::start(Operation operation, int row) {
  if (m_worker.joinable() || m_root.empty()) {
    return;
  }

  m_operation = operation;
  m_finished = false;
  m_worker = std::jthread([this, root = m_root, operation, row, message = std::string(m_message->text()), expected = m_state](std::stop_token stop) {
    git::Repository repository(root, stop);
    m_incoming = repository.execute(operation, expected, row, message);
    m_finished.store(true, std::memory_order_release);
  });

  m_status->setText(glacier::tr("Working…"));
  update();
}

void GitDialog::poll() {
  if (!m_ready) {
    return;
  }

  if (m_worker.joinable()) {
    if (!m_finished.load(std::memory_order_acquire)) {
      return;
    }

    m_worker.join();
    if (!m_discover) {
      auto result = std::move(m_incoming);
      const bool showing = m_operation == Operation::Diff || m_operation == Operation::History;
      if (!showing || !result) {
        if (result.state.available() || result.failure == git::Failure::Unavailable || result.failure == git::Failure::UnsafeConfig) {
          m_state = std::move(result.state);
        }

        if (isOpen()) {
          populate();
        }
      }

      if (!result) {
        m_status->setText(failure(result.failure));
        details(result.detail);
      } else {
        if (m_operation == Operation::Commit) {
          m_message->setText({});
        }

        if (m_state.conflicts) {
          m_status->setText(failure(git::Failure::Conflict));
        } else {
          m_status->setText(m_state.changes.empty() ? glacier::tr("Working tree clean") : glacier::trFormat("Changed files: {}", m_state.changes.size()));
        }

        details(result.detail);
        if (m_operation == Operation::Pull) {
          pulled.emit();
        }

        if (!showing && isOpen() && m_paths->rowCount() > 0) {
          preview(m_paths->selectedRow());
        }
      }

      update();
    }
  }

  if (m_discover) {
    m_discover = false;
    start(Operation::Refresh);
  }
}

void GitDialog::setHistory(bool history) {
  m_showHistory = history;
  m_selected = 0;
  populate();
  if (m_paths->rowCount()) {
    preview(0);
  }
}

void GitDialog::confirm(Operation operation) {
  if (!m_state.tracking() || busy()) {
    return;
  }

  m_confirming = operation;
  const auto& url = operation == Operation::Pull ? m_state.fetchUrl : m_state.pushUrl;
  m_status->setText(glacier::trFormat("Remote: {}", displayPath(url.substr(0, url.find_first_of("?#")))));
  m_question->setText(operation == Operation::Pull ? glacier::trFormat("Fast-forward {} from {} and reload the project?", m_state.branch, m_state.remote)
                                                   : glacier::trFormat("Push {} to {}?", m_state.branch, m_state.remote));
  update();
}

void GitDialog::update() {
  const bool confirming = m_confirming.has_value();
  const bool enabled = !busy() && !confirming && available();
  const bool write = enabled && !m_state.conflicts;
  const int row = m_paths->selectedRow();
  const auto* file = !m_showHistory && row >= 0 && size_t(row) < m_state.changes.size() ? &m_state.changes[row] : nullptr;
  m_paths->setEnabled(enabled);
  m_changes->setEnabled(enabled && m_showHistory);
  m_history->setEnabled(enabled && !m_showHistory);
  m_stage->setEnabled(write && file && file->unstaged());
  m_unstage->setEnabled(write && file && file->staged());
  m_refresh->setEnabled(!busy() && !confirming);
  m_pull->setEnabled(write && m_canPull && m_state.changes.empty() && !m_state.fetchUrl.empty());
  m_push->setEnabled(write && !m_state.head.empty() && !m_state.pushUrl.empty());
  m_message->setVisible(!confirming);
  m_message->setEnabled(enabled);
  m_commit->setVisible(!confirming);
  m_commit->setEnabled(write && !m_state.stagedState.empty() && m_message->text().find_first_not_of(" \t\r\n") != std::string_view::npos);
  m_confirm->setVisible(confirming);
  m_cancel->setVisible(confirming);
  m_question->setVisible(confirming);
}

void GitDialog::populate() {
  m_loading = true;
  m_message->setPlaceholderText(glacier::tr("Commit message"));
  auto branch = m_state.branch.empty() ? glacier::trFormat("Detached HEAD {}", m_state.head.substr(0, 8)) : m_state.branch;
  if (m_state.tracking()) {
    branch += " → " + m_state.remote + "/" + m_state.upstream.substr(11);
  }

  m_branch->setText(std::move(branch));
  m_paths->clearRows();
  if (m_showHistory) {
    m_paths->setHeaders({glacier::tr("Commit"), glacier::tr("Date"), glacier::tr("Subject")});
    m_paths->setColumnWidth(0, 86);
    m_paths->setColumnWidth(1, 100);
    for (const auto& c : m_state.history) {
      m_paths->addRow({c.id.substr(0, 8), c.date, c.subject});
    }
  } else {
    m_paths->setHeaders({glacier::tr("Staged"), glacier::tr("Local"), glacier::tr("Path")});
    m_paths->setColumnWidth(0, 86);
    m_paths->setColumnWidth(1, 86);
    for (const auto& file : m_state.changes) {
      m_paths->addRow({file.index == '?' ? std::string{} : describe(file.index), describe(file.worktree), displayPath(file.path)});
    }
  }

  m_preview->setHeaders({m_showHistory ? glacier::tr("Commit details") : glacier::tr("Diff")});
  m_preview->clearRows();
  m_selected = glacier::util::clamp(m_selected, 0, glacier::util::max(0, m_paths->rowCount() - 1));
  m_paths->setSelectedRow(m_paths->rowCount() ? m_selected : -1);
  m_loading = false;
  update();
}

void GitDialog::preview(int row) {
  if (row < 0 || busy() || m_confirming) {
    return;
  }

  m_selected = row;
  start(m_showHistory ? Operation::History : Operation::Diff, row);
}

void GitDialog::details(std::string_view text) {
  m_preview->clearRows();
  while (!text.empty() && m_preview->rowCount() < 4096) {
    const auto n = text.find('\n');
    // Large minified JSON files frequently appear as a single diff line.
    // Bound each row while keeping continuation boundaries valid UTF-8.
    auto length = std::min<size_t>(n, std::min<size_t>(text.size(), 96));
    while (length && length < text.size() && (static_cast<unsigned char>(text[length]) & 0xc0) == 0x80) {
      --length;
    }

    if (!length && n != 0) {
      length = 1;
    }

    auto line = text.substr(0, length);
    m_preview->addRow({std::string(line)});
    if (!line.empty() && (line.front() == '-' || line.front() == '+')) {
      auto color = glacier::Color::fromHex(line.front() == '+' ? 0x53bc83 : 0xee7878);
      m_preview->setCellRuns(m_preview->rowCount() - 1, 0, {{std::string(line), color}});
    }

    text.remove_prefix(length + (length == n));
  }

  if (!text.empty()) {
    m_preview->addRow({glacier::tr("More lines omitted")});
  }
}

void GitDialog::layout(glacier::Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {904, 590});
  auto g = geometry();
  m_form->setGeometry(g);
}

void GitDialog::handle(glacier::render::Renderer&, const glacier::render::InputEvent& event, glacier::Rect area) {
  using enum glacier::render::InputEventType;
  if (!isOpen() || handleMove(event, area)) {
    return;
  }

  if (event.type == KeyEscape) {
    if (m_confirming) {
      m_status->setText({});
      m_confirming.reset();
      update();
    } else {
      reject();
    }

    return;
  }

  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
  }

  for (auto* table : {m_paths, m_preview}) {
    if (!table->isEnabled()) {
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
      glacier::FocusChain(*m_form).handleEvent(event);
      table->handleClick(point, event.clicks);
      return;
    }
  }

  m_form->handleEvent(event);
}

void GitDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
