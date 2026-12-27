#include "Editor/Scripting/Preview/ScriptPreviewDialog.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "Editor/Scripting/Preview/ScriptPreviewDialog.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/Layout.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/views/TreeView.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Color;
using glacier::Rect;
using glacier::tr;
using glacier::trFormat;

ScriptPreviewDialog::ScriptPreviewDialog()
: Dialog(tr("Script Preview"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings form(*m_form, "ScriptPreviewDialog");
  if (!form.load<glacier::generated::SCRIPT_PREVIEW_DIALOG>()) {
    return;
  }

  form.bind(m_stage, "drawing");
  form.bind(m_state, "gameState");
  form.bind(m_console, "console");
  form.bind(m_consoleGroup, "consoleGroup");
  form.bind(m_footer, "previewFooter");
  form.bind(m_inspect, "inspect");
  form.bind(m_location, "sourceLocation");
  form.bind(m_close, "closePreview");
  m_ready = form.valid();
  if (!m_ready) {
    return;
  }

  m_console->setSizePolicy(glacier::SizePolicy::ignored());
  m_state->setColumnsResizable(true);
  m_inspect->toggled.connect([this](bool enabled) {
    m_state->setVisible(enabled && !m_result.inspections.empty());
  });
  m_close->clicked.connect([this] {
    reject();
  });
  m_location->clicked.connect([this] {
    const int line = m_result.line;
    const int column = util::max(1, m_result.column);
    if (isOpen() && line > 0) {
      accept();
      locationRequested.emit(line, column);
    }
  });

  finished.connect([this](glacier::DialogCode) {
    m_result = {};
    m_state->clear();
    m_console->setText({});
  });
}

void ScriptPreviewDialog::populateState() {
  m_state->clear();
  m_state->setHeaders({tr("Name"), tr("Value")});
  auto& roots = m_state->roots();
  for (const auto& field : m_result.inspections) {
    const auto label = tr(field.group);
    auto group = std::ranges::find(roots, label, &glacier::TreeNode::label);
    if (group == roots.end()) {
      m_state->addRootItem(label);
      group = std::prev(roots.end());
    }

    auto& row = group->children.emplace_back();
    row.label = field.group == "Stage" || field.group == "Preview" ? tr(field.name) : field.name;
    row.columns.push_back(field.value);
  }

  m_inspect->setVisible(!roots.empty());
  m_inspect->setChecked(false);
  m_state->setVisible(false);
}

bool ScriptPreviewDialog::show(ScriptPreview::Result result, ScriptPreview::Version version, int width, int height) {
  if (!m_ready || isOpen() || width <= 0 || height <= 0 || width > ScriptPreview::MAX_DIMENSION || height > ScriptPreview::MAX_DIMENSION) {
    return false;
  }

  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_width = width;
  m_height = height;
  m_result = std::move(result);
  const auto* profile = version == ScriptPreview::Version::MZ ? "MZ" : "MV";
  setTitle(trFormat("Script Preview — {} · {} × {}", profile, width, height));
  populateState();
  std::string console = m_result.stopped ? tr("Stopped at breakpoint.") : m_result.error;
  for (const auto& message : m_result.messages) {
    if (!console.empty()) {
      console.push_back('\n');
    }

    console.append(message);
  }

  m_console->setText(console.empty() ? tr("No console output.") : std::move(console));
  m_location->setVisible(m_result.line > 0);
  if (m_result.line > 0) {
    m_location->setText(trFormat("Go to line {}", m_result.line));
  }

  m_buttons.refresh();
  setOpen(true);
  m_close->setFocused(true);
  return true;
}

void ScriptPreviewDialog::layoutForm(Rect viewport) {
  // Fit the stage to the available space. A narrow viewport keeps both the console
  // and the footer accessible while the inspector shares the drawing area's width.
  const auto padding = glacier::Margins::uniform(12);
  const float gap = m_form->rootWidget()->layout()->spacing();
  const float footer = util::max(36.F, m_buttons.metrics().height);
  const float console = util::clamp(viewport.height * .16F, 72.F, 112.F);
  const float inspector = util::clamp(viewport.width * .34F, 144.F, 340.F);
  const float width = util::clamp(static_cast<float>(m_width), 560.F, 1024.F) + (m_state->isVisible() ? inspector + gap : 0);
  const float height = util::clamp(static_cast<float>(m_height), 250.F, 720.F) + TITLE_BAR_HEIGHT + console + footer + (2 * gap);
  layoutIn(viewport, {.width = width + padding.horizontal(), .height = height + padding.vertical()});
  m_state->setFixedWidth(inspector);
  m_consoleGroup->setFixedHeight(console);
  m_footer->setFixedHeight(footer);
  m_form->setGeometry(contentsRect().inset(padding));
  m_buttons.layout(m_footer->geometry(), {nullptr, m_close, nullptr}, {m_inspect, m_location});
}

void ScriptPreviewDialog::handle(const render::InputEvent& event, Rect viewport) {
  if (!isOpen()) {
    return;
  }

  layoutForm(viewport);
  if (handleMove(event, viewport)) {
    if (isOpen()) {
      layoutForm(viewport);
    }

    return;
  }

  if (event.type == render::InputEventType::KeyEscape) {
    reject();
    return;
  }

  m_form->handleEvent(event);
}

void ScriptPreviewDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  layoutForm(viewport);
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3F));
  Dialog::render(renderer, theme);

  const auto bounds = m_stage->geometry();
  renderer.pushClipRect(bounds);
  renderer.drawRectFilled(bounds, theme.palette.base);
  if (!m_result.error.empty() || m_result.commands.empty()) {
    const bool failed = !m_result.error.empty();
    renderer.drawCenteredText(bounds, failed ? tr("Script stopped") : tr("No drawing commands"), failed ? theme.palette.danger : theme.palette.textSecondary);
  } else {
    // The stage is a physical game canvas even in a right-to-left editor.
    const auto frame = PIXIShim::previewFrame(bounds, m_width, m_height);
    renderer.drawRectFilled(frame, Color::fromHex(0xe9ebee));
    PIXIShim::drawPreview(renderer, bounds, m_result, m_width, m_height);
  }

  renderer.popClipRect();
}
} // namespace editor
