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
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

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
template <class View, class Lines>
void applySourceLines(View& view, Lines left, Lines right) {
  if constexpr (requires { view.setLineNumbers(std::move(left), std::move(right)); }) {
    view.setLineNumbers(std::move(left), std::move(right));
  }
}

template <class View, class Handler>
void connectGaps(View& view, Handler handler) {
  if constexpr (requires { view.gapRequested; }) {
    view.gapRequested.connect(std::move(handler));
  }
}

template <class View>
std::vector<int> displayHunks(View& view, const git::GitPatch& file, int anchor = -1, bool fromTop = true) {
  using Difference = std::remove_cvref_t<decltype(view.difference())>;
  if constexpr (requires { typename Difference::Section; }) {
    std::vector<typename Difference::Section> sections;
    std::vector<std::size_t> left;
    std::vector<std::size_t> right;
    std::vector<std::string> labels;
    labels.reserve(file.gaps.size());
    const auto addGap = [&](std::size_t index) {
      if constexpr (requires { view.gapRequested; }) {
        if (index >= file.gaps.size()) {
          return;
        }

        const auto& gap = file.gaps.at(index);
        const std::string_view text = gap.text;
        const auto append = [&](std::string_view lines, std::size_t start, std::size_t count) {
          if (!lines.empty()) {
            sections.push_back({.title = {}, .left = lines, .right = lines, .continuation = true});
            for (std::size_t line = start; line < start + count; ++line) {
              left.push_back(gap.leftLine + line);
              right.push_back(gap.rightLine + line);
            }
          }
        };

        append(text.substr(0, gap.topBytes), 0, gap.topLines);
        if (gap.remaining() > 0) {
          labels.push_back(gap.remaining() == 1 ? tr("1 unchanged line") : trFormat("{} unchanged lines", gap.remaining()));
          sections.push_back({.title = labels.back(), .left = {}, .right = {}, .gap = static_cast<int>(index)});
        }

        append(text.substr(text.size() - gap.bottomBytes), gap.lineCount - gap.bottomLines, gap.bottomLines);
      }
    };

    for (std::size_t index = 0; index < file.hunks.size(); ++index) {
      addGap(index);
      const auto& hunk = file.hunks.at(index);
      sections.push_back(
          {.title = hunk.header, .left = std::string_view(file.left).substr(hunk.left.start, hunk.left.length), .right = std::string_view(file.right).substr(hunk.right.start, hunk.right.length)});
      left.append_range(std::span(file.leftLines).subspan(hunk.left.firstLine, hunk.left.lineCount));
      right.append_range(std::span(file.rightLines).subspan(hunk.right.firstLine, hunk.right.lineCount));
    }

    addGap(file.hunks.size());
    if constexpr (requires { view.gapRequested; }) {
      view.setSections(sections, anchor, fromTop);
    } else {
      view.setSections(sections);
    }

    view.setLineNumbers(std::move(left), std::move(right));
    const auto& diff = view.difference();
    std::vector<int> starts;
    starts.reserve(file.hunks.size());
    int rowIndex = 0;
    int nextChange = 0;
    for (const auto& row : diff.rows()) {
      if (diff.heading(rowIndex).starts_with("@@ -")) {
        starts.push_back(nextChange);
      } else if (row.change >= 0) {
        nextChange = row.change + 1;
      }

      ++rowIndex;
    }

    return starts;
  } else {
    view.setTexts(file.left, file.right);
    return {};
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
    start(Operation::Stage, selected());
  });
  m_unstage->clicked.connect([this] {
    start(Operation::Unstage, selected());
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
  for (auto* tree : {&m_workFiles, &m_files}) {
    tree->view->setBranchLines(glacier::TreeView::BranchLines::Solid);
    tree->view->expansionChanged.connect([this, tree](int, bool) {
      // TreeView selects the disclosure row before emitting this signal.
      // Restore the file by model index without reloading the current hunk.
      const int file = tree == &m_workFiles ? m_controller.row() : m_file;
      tree->indexFiles();
      if (file < 0) {
        return;
      }

      const auto entry = std::ranges::find(tree->visible, file);
      if (entry != tree->visible.end()) {
        m_loading = true;
        tree->view->setSelectedRow(static_cast<int>(entry - tree->visible.begin()));
        m_loading = false;
        update();
      }
    });
  }

  m_workFiles.view->setColumnsResizable(true);
  m_workFiles.view->selectionChanged.connect([this](int) {
    if (!m_loading && !m_controller.history()) {
      const int row = m_workFiles.selected();
      if (row >= 0) {
        preview(row);
      } else {
        update();
      }
    }
  });

  m_files.view->selectionChanged.connect([this](int) {
    const int file = m_files.selected();
    if (!m_loading && file >= 0) {
      showFile(file);
    }
  });

  connectGaps(*m_preview, [this](int gap, bool fromTop) {
    if (m_controller.reveal(gap, fromTop)) {
      refreshContext(gap, fromTop);
    }
  });

  m_preview->currentChanged.connect([this](int change) {
    if (change < 0 || m_hunkChanges.empty()) {
      return;
    }

    const auto next = std::ranges::upper_bound(m_hunkChanges, change);
    if (next != m_hunkChanges.begin()) {
      updateHunk(static_cast<int>(next - m_hunkChanges.begin()) - 1);
    }
  });

  m_previousHunk->clicked.connect([this] {
    showHunk(m_hunk - 1);
  });
  m_nextHunk->clicked.connect([this] {
    showHunk(m_hunk + 1);
  });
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
  if (!form.load<glacier::generated::GIT_DIALOG>()) {
    return false;
  }

  form.bind(m_branch, "branch");
  form.bind(m_message, "message");
  form.bind(m_status, "status");
  form.bind(m_question, "question");
  form.bind(m_hunkBar, "hunkBar");
  form.bind(m_hunkTitle, "hunkTitle");
  form.bind(m_hunkCount, "hunkCount");
  form.bind(m_previousHunk, "previousHunk");
  form.bind(m_nextHunk, "nextHunk");
  form.bind(m_workFiles.view, "workFiles");
  form.bind(m_files.view, "files");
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
  if (m_controller.pollContext()) {
    refreshContext(0, true);
  }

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
  } else if (result->operation == Operation::Pull && !result->headChanged) {
    m_status->setText(tr("Already up to date."));
  } else {
    m_status->setText(state.changes.empty() ? tr("Working tree clean") : trFormat("Changed files: {}", state.changes.size()));
  }

  if (!result->showing() && isOpen() && selected() >= 0) {
    preview(selected());
  }

  update();
  if (result->operation == Operation::Pull && result->headChanged) {
    pulled.emit();
  }
}

void GitDialog::setHistory(bool history) {
  m_controller.setHistory(history);
  populate();
  if (selected() >= 0) {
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
  const auto actions = m_controller.actions(selected(), m_message->text());
  m_files.view->setEnabled(actions.enabled);
  m_workFiles.view->setEnabled(actions.enabled);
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
  m_paths->setVisible(m_controller.history());
  m_workFiles.view->setVisible(!m_controller.history());
  if (m_controller.history()) {
    m_graph.populate(*m_paths, state.history);
    const int count = m_paths->rowCount();
    m_paths->setSelectedRow(count > 0 ? util::clamp(m_controller.row(), 0, count - 1) : -1);
  } else {
    populateFiles(m_workFiles, true);
  }

  details({});
  m_loading = false;
  update();
}

void GitDialog::preview(int row) {
  if (row < 0 || m_controller.model().busy() || m_controller.confirming()) {
    return;
  }

  start(m_controller.history() ? Operation::History : Operation::Diff, row);
}

void GitDialog::details(std::string_view text) {
  m_controller.loadPatch(text, tr("Staged"), tr("Unstaged"));
  const auto& patches = m_controller.patches();
  populateFiles(m_files, false);
  m_summary->clearRows();
  m_summary->setHeaders({tr("Commit details")});
  std::string_view summary = patches.summary;
  while (!summary.empty()) {
    const auto newline = summary.find('\n');
    const auto line = summary.substr(0, newline);
    if (!line.empty()) {
      m_summary->addRow({std::string(line)});
    }

    summary.remove_prefix(newline == std::string_view::npos ? summary.size() : newline + 1);
  }

  m_summary->setVisible(m_summary->rowCount() > 0);
}

int GitDialog::FileTree::selected() const {
  const int row = view->selectedRow();
  return row >= 0 && std::cmp_less(row, visible.size()) ? visible.at(static_cast<std::size_t>(row)) : -1;
}

int GitDialog::selected() const {
  return m_controller.history() ? m_paths->selectedRow() : m_workFiles.selected();
}

void GitDialog::populateFiles(FileTree& tree, bool working) {
  struct Folder {
    std::map<std::string, Folder> children;
    std::vector<int> files;
  };

  const auto& files = m_controller.patches().files;
  const auto& changes = m_controller.model().state().changes;
  const auto count = working ? changes.size() : files.size();
  const auto pathAt = [&](std::size_t index) -> const std::string& {
    return working ? changes.at(index).path : files.at(index).path;
  };
  Folder root;
  for (std::size_t index = 0; index < count; ++index) {
    auto* folder = &root;
    if (!working && !files.at(index).section.empty()) {
      folder = &folder->children.try_emplace(files.at(index).section).first->second;
    }

    std::string_view path = pathAt(index);
    for (auto slash = path.find('/'); slash != std::string_view::npos; slash = path.find('/')) {
      folder = &folder->children.try_emplace(std::string(path.substr(0, slash))).first->second;
      path.remove_prefix(slash + 1);
    }

    folder->files.push_back(static_cast<int>(index));
  }

  tree.view->clear();
  tree.leaves.clear();
  if (working) {
    tree.view->setHeaders({tr("Path"), tr("Staged"), tr("Local")});
    tree.view->setColumnWidth(1, 86);
    tree.view->setColumnWidth(2, 86);
  } else {
    tree.view->setHeaders({tr("Changed files")});
  }

  const auto append = [&](const auto& self, const Folder& folder, std::vector<glacier::TreeNode>& nodes) -> void {
    for (const auto& [name, child] : folder.children) {
      auto& node = nodes.emplace_back();
      node.label = displayPath(name);
      self(self, child, node.children);
    }

    for (const int index : folder.files) {
      const auto& path = pathAt(static_cast<std::size_t>(index));
      const auto slash = path.rfind('/');
      nodes.emplace_back().label = displayPath(slash == std::string::npos ? path : path.substr(slash + 1));
      if (working) {
        const auto& file = changes.at(static_cast<std::size_t>(index));
        nodes.back().columns = {file.index == '?' ? std::string{} : describe(file.index), describe(file.worktree)};
      }

      tree.leaves.push_back(index);
    }
  };

  append(append, root, tree.view->roots());
  tree.indexFiles();
  if (!working) {
    tree.view->setVisible(count > 0 && (m_controller.history() || count > 1));
    if (count == 0) {
      showFile(-1);
    }
  }

  if (count > 0) {
    const int target = working ? util::min(m_controller.row(), static_cast<int>(count) - 1) : 0;
    const auto first = std::ranges::find(tree.visible, target);
    tree.view->setSelectedRow(static_cast<int>(first - tree.visible.begin()));
  }
}

void GitDialog::FileTree::indexFiles() {
  // Expansion changes visible row indices but never the order of the leaves.
  visible.clear();
  std::size_t leaf{};
  const auto visit = [&](const auto& self, const auto& nodes, bool shown) -> void {
    for (const auto& node : nodes) {
      if (shown) {
        visible.push_back(node.children.empty() ? leaves.at(leaf) : -1);
      }

      if (node.children.empty()) {
        ++leaf;
      } else {
        self(self, node.children, shown && node.expanded);
      }
    }
  };

  visit(visit, view->roots(), true);
}

void GitDialog::showFile(int row) {
  m_file = row;
  m_controller.selectFile(row);
  m_hunkChanges.clear();
  m_hunk = 0;
  m_hunkBar->setVisible(false);
  m_preview->setHeaders(tr("Before"), tr("After"));
  const auto& files = m_controller.patches().files;
  if (row < 0 || !std::cmp_less(row, files.size())) {
    m_preview->setTexts({}, {});
    return;
  }

  const auto& file = files.at(static_cast<std::size_t>(row));
  m_preview->setJsonHighlighting(file.path.ends_with(".json"));
  if (file.hunks.empty()) {
    m_preview->setTexts(file.left, file.right);
    applySourceLines(*m_preview, file.leftLines, file.rightLines);
    return;
  }

  m_hunkChanges = displayHunks(*m_preview, file);
  if (!m_hunkChanges.empty()) {
    m_hunkBar->setVisible(true);
    m_hunkTitle->setText(displayPath(file.path));
    m_hunkTitle->setToolTip(displayPath(file.path));
    m_previousHunk->setToolTip(tr("Previous hunk"));
    m_nextHunk->setToolTip(tr("Next hunk"));
    updateHunk(0);
  }
}

void GitDialog::refreshContext(int gap, bool fromTop) {
  const auto& files = m_controller.patches().files;
  if (m_file >= 0 && std::cmp_less(m_file, files.size())) {
    m_hunkChanges = displayHunks(*m_preview, files.at(static_cast<std::size_t>(m_file)), gap, fromTop);
  }
}

void GitDialog::showHunk(int index) {
  if (index < 0 || !std::cmp_less(index, m_hunkChanges.size())) {
    return;
  }

  m_preview->setCurrentChange(m_hunkChanges.at(static_cast<std::size_t>(index)));
  updateHunk(index);
}

void GitDialog::updateHunk(int index) {
  m_hunk = index;
  m_hunkCount->setText(std::format("{} / {}", index + 1, m_hunkChanges.size()));
  m_previousHunk->setEnabled(index > 0);
  m_nextHunk->setEnabled(std::cmp_less(index + 1, m_hunkChanges.size()));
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

  for (auto* tree : {m_workFiles.view, m_files.view}) {
    if (tree->isVisible() && tree->isEnabled() && tree->handleEvent(event)) {
      return;
    }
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
