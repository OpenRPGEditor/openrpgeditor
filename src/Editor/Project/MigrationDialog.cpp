#include "Editor/Project/MigrationDialog.hpp"
#include "Editor/App/EditorExit.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Project/MigrationReview.ui.hpp"
#include "Editor/Project/MigrationWarning.ui.hpp"
#include "Editor/Project/ProjectMigration.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/render/Renderer.hpp"
#include <filesystem>

#include <algorithm>
#include <chrono>
#include <thread>

namespace editor {

namespace {
std::string displayPath(const std::filesystem::path& file) {
  const auto bytes = file.generic_u8string();
  std::string path(bytes.begin(), bytes.end());
  for (auto& c : path) {
    if (static_cast<unsigned char>(c) < 32) {
      c = ' ';
    }
  }

  return path;
}

std::string lineNumber(int index) {
  return index < 0 ? "—" : std::to_string(index + 1);
}
} // namespace

MigrationDialog::MigrationDialog(std::span<const SettingsConflict> conflicts)
: glacier::Dialog(glacier::tr("Project settings conflict"))
, m_conflicts(conflicts)
, m_drafts(conflicts.size()) {
  m_ready = !conflicts.empty() && setup();
  setOpen(m_ready);
}

bool MigrationDialog::setup() {
  m_active = m_warning = emplaceChild<glacier::JsonLayout>();
  m_review = emplaceChild<glacier::JsonLayout>();
  m_review->setVisible(false);
  if (!m_review->factory().find("DiffView")) {
    m_review->factory().registerType<glacier::DiffView>("DiffView", "Views", "Widget");
  }

  FormBindings warning(*m_warning, "MigrationWarning");
  FormBindings reviewForm(*m_review, "MigrationReview");
  if (!warning.load<glacier::generated::MIGRATION_WARNING>() || !reviewForm.load<glacier::generated::MIGRATION_REVIEW>()) {
    return false;
  }

  glacier::Label* summary{};
  glacier::PushButton *replace{}, *merge{}, *manual{}, *cancel{}, *back{}, *leftFile{}, *rightFile{};
  warning.bind(summary, "summary");
  warning.bind(replace, "replace");
  warning.bind(merge, "merge");
  warning.bind(manual, "manual");
  warning.bind(cancel, "cancel");
  reviewForm.bind(m_files, "files");
  reviewForm.bind(m_changes, "changes");
  reviewForm.bind(m_diff, "comparison");
  reviewForm.bind(leftFile, "leftFile");
  reviewForm.bind(rightFile, "rightFile");
  reviewForm.bind(m_status, "status");
  reviewForm.bind(m_backup, "backup");
  reviewForm.bind(m_apply, "apply");
  reviewForm.bind(back, "cancel");
  if (!warning.valid() || !reviewForm.valid()) {
    return false;
  }

  summary->setText(m_conflicts.size() == 1 ? glacier::trFormat("This path differs in editor and oreconfig: {}", displayPath(m_conflicts.front().relative))
                                           : glacier::trFormat("{} paths differ in editor and oreconfig. Choose how to resolve them.", m_conflicts.size()));
  if (std::ranges::any_of(m_conflicts, &SettingsConflict::currentFolder)) {
    summary->setText(glacier::trFormat("{} conflicts. Replace will also remove conflicting oreconfig folders and their contents.", m_conflicts.size()));
  }

  replace->clicked.connect([this] {
    chooseAll(SettingsChoice::UsePrevious);
  });

  merge->clicked.connect([this] {
    chooseAll(SettingsChoice::UseCurrent);
  });

  manual->clicked.connect([this] {
    review();
  });

  cancel->clicked.connect([this] {
    reject();
  });

  back->clicked.connect([this] {
    reject();
  });

  m_files->setHeaders({glacier::tr("File"), glacier::tr("Keep"), glacier::tr("Backup")});
  m_changes->setHeaders({glacier::tr("oreconfig line"), glacier::tr("editor line"), glacier::tr("Keep")});
  for (auto* table : {m_files, m_changes}) {
    table->setColumnsResizable(true);
  }

  m_files->setColumnWidth(0, 310);
  m_files->setColumnWidth(1, 116);
  m_changes->setColumnWidth(0, 133);
  m_changes->setColumnWidth(1, 119);
  m_files->rowSelected.connect([this](int row) {
    selectFile(row);
  });

  m_changes->rowSelected.connect([this](int row) {
    if (!m_loading && row >= 0 && row != m_diff->currentChange()) {
      m_diff->setCurrentChange(row);
    }
  });

  m_diff->currentChanged.connect([this](int row) {
    if (m_loading || row < 0 || m_file < 0) {
      return;
    }

    m_drafts[m_file].selected = row;
    m_changes->setSelectedRow(row);
  });

  leftFile->clicked.connect([this] {
    choose(Side::Left, true);
  });

  rightFile->clicked.connect([this] {
    choose(Side::Right, true);
  });

  auto& fonts = glacier::FontManager::current();
  for (const auto* name : {"Noto Sans Mono", "Consolas", "Menlo", "DejaVu Sans Mono"}) {
    if (!fonts.findFont(name) && !fonts.registerSystemFont(name)) {
      continue;
    }

    if (const auto* face = fonts.findFont(name)) {
      auto font = *face;
      font.pointSize = fonts.defaultFont().pointSize;
      font.hinting = glacier::FontHinting::Slight;
      if (m_diff->setFont(font)) {
        break;
      }
    }
  }

  m_diff->setChangeActionsVisible(true);
  m_diff->changeRequested.connect([this](int row, Side side) {
    if (m_loading || m_file < 0 || row < 0 || row >= m_diff->changeCount()) {
      return;
    }

    m_diff->setCurrentChange(row);
    choose(side, false);
  });

  m_backup->toggled.connect([this](bool backup) {
    if (m_loading || m_file < 0) {
      return;
    }

    m_drafts[m_file].decision.backup = backup;
    update();
  });

  m_apply->clicked.connect([this] {
    if (m_apply->isEnabled()) {
      accept();
    }
  });

  return true;
}

glacier::Widget* MigrationDialog::control(std::string_view id) const {
  return m_active ? m_active->widget(id) : nullptr;
}

bool MigrationDialog::collect(std::span<SettingsDecision> decisions) const {
  if (!m_ready || result() != glacier::DialogCode::Accepted || decisions.size() != m_drafts.size()) {
    return false;
  }

  if (std::ranges::any_of(m_drafts, [](const Draft& draft) {
        return !draft.valid || draft.decision.choice == SettingsChoice::Cancel;
      })) {
    return false;
  }

  for (size_t i = 0; i < m_drafts.size(); ++i) {
    decisions[i] = m_drafts[i].decision;
  }

  return true;
}

void MigrationDialog::chooseAll(SettingsChoice choice) {
  for (auto& file : m_drafts) {
    file.decision = {choice, choice == SettingsChoice::UseCurrent, {}};
  }

  accept();
}

void MigrationDialog::review() {
  m_warning->setVisible(false);
  m_active = m_review;
  m_review->setVisible(true);
  setTitle(glacier::tr("Resolve project settings"));
  for (const auto& conflict : m_conflicts) {
    m_files->addRow({displayPath(conflict.relative), glacier::tr("Unresolved"), glacier::tr("Yes")});
  }

  m_files->setSelectedRow(0);
  selectFile(0);
}

void MigrationDialog::selectFile(int index) {
  if (index < 0 || index >= int(m_conflicts.size()) || index == m_file) {
    return;
  }

  m_loading = true;
  m_file = index;
  const auto& file = m_conflicts[index];
  auto& draft = m_drafts[index];
  const bool text = file.comparison == Comparison::Text;
  const auto path = displayPath(file.relative);
  m_diff->setHeaders("oreconfig/" + path, "editor/" + path);
  const auto extension = file.relative.extension().u8string();
  m_diff->setJsonHighlighting(text && (extension == u8".json" || extension == u8".JSON"));
  m_diff->setTexts(file.current, file.previous);
  m_changes->clearRows();
  if (text) {
    const auto& difference = m_diff->difference();
    draft.changes.resize(difference.changes().size());
    for (const auto& change : difference.changes()) {
      const auto& row = difference.rows()[change.first];
      m_changes->addRow({lineNumber(row.left), lineNumber(row.right), {}});
      updateChange(m_changes->rowCount() - 1);
    }

    m_diff->setCurrentChange(draft.selected);
    m_changes->setSelectedRow(draft.selected);
  }

  m_backup->setChecked(draft.decision.backup);
  m_changes->setEnabled(text);
  m_loading = false;
  update();
}

void MigrationDialog::updateChange(int index) {
  const auto choice = m_drafts[m_file].changes[index];
  m_diff->setResolution(index, choice);
  m_changes->setCellText(index, 2, !choice ? glacier::tr("Unresolved") : *choice == Side::Left ? "oreconfig" : "editor");
}

void MigrationDialog::choose(Side side, bool whole) {
  if (m_file < 0) {
    return;
  }

  auto& draft = m_drafts[m_file];
  auto& decision = draft.decision;
  if (whole) {
    for (int i = 0; i < int(draft.changes.size()); ++i) {
      draft.changes[i] = side;
      updateChange(i);
    }
  } else {
    if (draft.selected < 0 || draft.selected >= int(draft.changes.size())) {
      return;
    }

    draft.changes[draft.selected] = side;
    updateChange(draft.selected);
  }

  draft.valid = true;
  decision.combined.clear();
  if (whole) {
    decision.choice = side == Side::Left ? SettingsChoice::UseCurrent : SettingsChoice::UsePrevious;
  } else if (std::ranges::any_of(draft.changes, [](const auto& choice) {
               return !choice;
             })) {
    decision.choice = SettingsChoice::Cancel;
  } else {
    std::vector<Side> choices;
    choices.reserve(draft.changes.size());
    for (auto choice : draft.changes) {
      choices.push_back(*choice);
    }

    if (std::ranges::all_of(choices, [side](Side value) {
          return value == side;
        })) {
      decision.choice = side == Side::Left ? SettingsChoice::UseCurrent : SettingsChoice::UsePrevious;
    } else {
      decision.choice = SettingsChoice::Combine;
      decision.combined = m_diff->difference().merged(choices);
      draft.valid = m_conflicts[m_file].validCombination(decision.combined);
    }
  }

  update();
}

void MigrationDialog::update() {
  const auto& draft = m_drafts[m_file];
  const auto& file = m_conflicts[m_file];
  const auto choice = draft.decision.choice;
  std::string kept;
  switch (choice) {
  case SettingsChoice::Cancel:
    kept = glacier::tr("Unresolved");
    break;
  case SettingsChoice::UseCurrent:
    kept = "oreconfig";
    break;
  case SettingsChoice::UsePrevious:
    kept = "editor";
    break;
  case SettingsChoice::Combine:
    kept = draft.valid ? glacier::tr("Mixed") : glacier::tr("Invalid");
    break;
  }

  m_files->setCellText(m_file, 1, std::move(kept));
  m_files->setCellText(m_file, 2, draft.decision.backup ? glacier::tr("Yes") : glacier::tr("No"));
  const auto pending = std::ranges::count_if(m_drafts, [](const Draft& entry) {
    return entry.decision.choice == SettingsChoice::Cancel;
  });

  const auto invalid = std::ranges::find(m_drafts, false, &Draft::valid);
  m_apply->setEnabled(pending == 0 && invalid == m_drafts.end());
  const auto counts = glacier::trFormat("Unresolved files: {}", pending);
  std::string status;
  if (invalid != m_drafts.end()) {
    status = glacier::trFormat("Invalid merged content in {}. Change the selection.", displayPath(m_conflicts[invalid - m_drafts.begin()].relative));
  } else if (file.comparison == Comparison::Directory) {
    status = file.currentFolder ? glacier::tr("Using editor replaces the entire oreconfig folder at this path.") : glacier::tr("Using editor replaces the oreconfig file with a folder.");
  } else if (file.comparison == Comparison::WholeFiles) {
    status = glacier::tr("This file is binary or too large to compare. Choose a whole file.");
  } else {
    const auto changes = std::ranges::count_if(draft.changes, [](const auto& choice) {
      return !choice;
    });

    status = changes ? glacier::trFormat("Unresolved changes here: {}. The result previews oreconfig until you choose.", changes)
                     : glacier::trFormat("{} of {} changes taken from editor.",
                                         std::ranges::count_if(draft.changes,
                                                               [](auto item) {
                                                                 return item == Side::Right;
                                                               }),
                                         draft.changes.size());
  }

  m_status->setText(counts + "    •    " + status);
}

void MigrationDialog::layout(glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  layoutIn(viewport,
           m_active == m_warning ? glacier::Size{704, 246} : glacier::Size{glacier::util::clamp(viewport.width - 32.f, 960.f, 1700.f), glacier::util::clamp(viewport.height - 32.f, 650.f, 1100.f)});
  m_active->setGeometry(contentsRect().inset(glacier::Margins::uniform(12)));
}

void MigrationDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isOpen() || handleMove(event, viewport)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (m_active == m_review) {
    const glacier::Vec2 point{event.x, event.y};
    if (event.type == MouseMove || event.type == MouseDown) {
      m_pointer = point;
    }

    if (m_diff->handleEvent(event)) {
      return;
    }

    for (auto* table : {m_files, m_changes}) {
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
        glacier::FocusChain(*m_active).handleEvent(event);
        table->handleClick(point, event.clicks);
        return;
      }

      if (table == m_changes && table->isFocused() && (event.type == KeyLeft || event.type == KeyRight)) {
        choose(event.type == KeyLeft ? Side::Left : Side::Right, false);
        return;
      }

      if (table->isFocused() && (event.type == KeyUp || event.type == KeyDown)) {
        table->setSelectedRow(table->selectedRow() + (event.type == KeyUp ? -1 : 1));
        return;
      }
    }
  }

  m_active->handleEvent(event);
}

MigrationResult offerSettingsMigration(glacier::render::Renderer& renderer, const glacier::Theme& theme, const std::filesystem::path& root, ExitOverlay* exit) {
  bool failed = false;
  const auto result = mergeProjectSettings(root, [&](auto conflicts, auto decisions) {
    MigrationDialog dialog(conflicts);
    if (!dialog.ready()) {
      failed = true;
      return false;
    }

    while (dialog.isOpen()) {
      if (!renderer.window().isOpen()) {
        return false;
      }

      const auto metrics = renderer.window().displayMetrics();
      const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
      dialog.layout(viewport);
      renderer.beginFrame(theme);
      dialog.render(renderer, theme);
      if (exit != nullptr) {
        exit->render(renderer, theme);
      }

      renderer.endFrame();
      glacier::render::InputEvent event;
      while (dialog.isOpen() && renderer.window().pollEvent(event)) {
        if (exit != nullptr && exit->handle(event, viewport)) {
          if (exit->confirmed()) {
            return false;
          }

          continue;
        }

        if (event.type == glacier::render::InputEventType::Quit) {
          return false;
        }

        dialog.handle(event, viewport);
      }

      if (dialog.isOpen()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
      }
    }

    return dialog.collect(decisions);
  });

  return failed ? MigrationResult::Failed : result;
}
} // namespace editor
