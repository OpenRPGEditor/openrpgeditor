#include "Editor/Database/CommonEventPreview.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/CommonEventPreview.ui.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"

#include <chrono>
#include <limits>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;

namespace {
constexpr double TICKS_PER_SECOND = 60.;
constexpr double MAX_CATCH_UP_SECONDS = .25;
} // namespace

CommonEventPreview::CommonEventPreview()
: glacier::Dialog(glacier::tr("Common Event Preview"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings fields(*m_form, "CommonEventPreview");
  if (!fields.load<glacier::generated::COMMON_EVENT_PREVIEW>()) {
    return;
  }

  fields.bind(m_play, "play");
  fields.bind(m_restart, "restart");
  fields.bind(m_fast, "fast");
  fields.bind(m_test, "test");
  fields.bind(m_picture, "picture");
  fields.bind(m_panel, "inputs");
  fields.bind(m_table, "inputList");
  fields.bind(m_enabled, "enabled");
  fields.bind(m_number, "number");
  fields.bind(m_timeline, "timeline");
  fields.bind(m_previous, "previous");
  fields.bind(m_frame, "frame");
  fields.bind(m_next, "next");
  fields.bind(m_status, "status");
  fields.bind(m_limitations, "limitations");
  fields.bind(m_footer, "footer");
  fields.bind(m_buttons.front(), "closePreview");
  m_ready = fields.valid();
  if (!m_ready) {
    return;
  }

  // The slider follows command order, even when the test panel is on the left.
  m_timeline->setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  m_frame->setIntegralValues(true);
  m_frame->setSingleStep(1);
  m_number->setRange(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
  m_play->clicked.connect([this] {
    play(!m_playing);
  });
  m_restart->clicked.connect([this] {
    m_playback.reset();
    m_playback.tick();
    updatePicture();
    play(true);
  });

  m_test->toggled.connect([this](bool visible) {
    m_panel->setVisible(visible);
    if (!visible) {
      m_table->clearHover();
      m_table->handleScrollBarEvent({.type = render::InputEventType::FocusLost});
    }
  });

  m_table->rowSelected.connect([this](int row) {
    selectInput(row);
  });
  m_enabled->toggled.connect([this](bool value) {
    setInput(false, value);
  });
  m_number->valueChanged.connect([this](int value) {
    setInput(true, value);
  });
  m_previous->clicked.connect([this] {
    seek(m_playback.current() - 1);
  });
  m_next->clicked.connect([this] {
    seek(m_playback.current() + 1);
  });
  m_frame->valueChanged.connect([this](float value) {
    if (!m_syncing) {
      seek(static_cast<int>(value) - 1);
    }
  });

  m_buttons.front()->clicked.connect([this] {
    accept();
  });
  finished.connect([this](glacier::DialogCode) {
    m_image = {};
    m_load = {};
    m_playback = {};
    m_inputs.clear();
    m_table->clearRows();
  });
}

bool CommonEventPreview::open(const nlohmann::ordered_json& list, const Names& switches, const Names& variables, Loader load) {
  if (!m_ready || isOpen() || !load) {
    return false;
  }

  setTitle(glacier::tr("Common Event Preview"));
  m_box.refresh();
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_table->handleScrollBarEvent({.type = render::InputEventType::FocusLost});
  m_pointer = {};
  m_load = std::move(load);
  m_fast->setChecked(false);
  m_test->setChecked(false);
  m_panel->setVisible(false);
  const bool valid = m_playback.load(list);
  populate(switches, variables);
  const int count = static_cast<int>(m_playback.frames().size());
  m_test->setEnabled(!m_inputs.empty() && count > 0);
  m_play->setEnabled(count > 0);
  m_restart->setEnabled(count > 0);
  m_fast->setEnabled(count > 0);
  m_frame->setEnabled(count > 1);
  m_syncing = true;
  m_frame->setRange(1, static_cast<float>(util::max(1, count)));
  m_syncing = false;
  const int skipped = m_playback.skipped();
  m_limitations->setText(skipped != 0 ? glacier::trFormat("Pictures only. Skipped commands: {}", skipped) : glacier::tr("Pictures only. Scripts are never run."));
  m_playback.tick();
  updatePicture();
  if (!valid) {
    m_status->setText(glacier::tr("Check the command list and its conditional branches."));
  } else if (count == 0) {
    m_status->setText(glacier::tr("No pictures with fixed filenames were found."));
  }

  play(count > 0);
  setOpen(true);
  return true;
}

void CommonEventPreview::populate(const Names& switches, const Names& variables) {
  m_table->clearRows();
  m_inputs.clear();
  m_table->setHeaders({glacier::tr("Test input"), glacier::tr("Value")});
  m_table->setColumnWidth(1, 84);
  const auto name = [](const Names& names, int id) {
    const auto item = names.find(id);
    return item == names.end() ? std::string{} : item->second;
  };

  for (const auto& [id, value] : m_playback.switches()) {
    m_inputs.push_back({.id = id, .variable = false});
    m_table->addRow({glacier::trFormat("Switch {} {}", id, name(switches, id)), value ? glacier::tr("On") : glacier::tr("Off")});
  }

  for (const auto& [id, value] : m_playback.variables()) {
    m_inputs.push_back({.id = id, .variable = true});
    m_table->addRow({glacier::trFormat("Variable {} {}", id, name(variables, id)), std::to_string(value)});
  }

  if (!m_inputs.empty()) {
    m_table->setSelectedRow(0);
  }
}

void CommonEventPreview::selectInput(int row) {
  if (row < 0 || std::cmp_greater_equal(row, m_inputs.size())) {
    return;
  }

  const auto [id, variable] = m_inputs.at(row);
  m_syncing = true;
  m_enabled->setVisible(!variable);
  m_number->setVisible(variable);
  if (variable) {
    m_number->setValue(m_playback.variables().at(id));
  } else {
    m_enabled->setChecked(m_playback.switches().at(id));
  }

  m_syncing = false;
}

void CommonEventPreview::setInput(bool variable, int value) {
  const int row = m_table->selectedRow();
  if (m_syncing || row < 0 || std::cmp_greater_equal(row, m_inputs.size()) || m_inputs.at(row).variable != variable) {
    return;
  }

  const int id = m_inputs.at(row).id;
  if (variable) {
    m_playback.setVariable(id, value);
    m_table->setCellText(row, 1, std::to_string(value));
  } else {
    m_playback.setSwitch(id, value != 0);
    m_table->setCellText(row, 1, value != 0 ? glacier::tr("On") : glacier::tr("Off"));
  }
}

void CommonEventPreview::play(bool active) {
  m_playing = active;
  m_play->setText(active ? glacier::tr("Pause") : glacier::tr("Play"));
  m_last = Clock::now();
  m_fraction = 0;
}

void CommonEventPreview::seek(int frame) {
  if (m_playback.seek(frame)) {
    play(false);
    updatePicture();
  }
}

void CommonEventPreview::updatePicture() {
  m_shown = m_playback.current();
  const auto& frames = m_playback.frames();
  m_previous->setEnabled(m_shown > 0);
  m_next->setEnabled(m_shown + 1 < static_cast<int>(frames.size()));
  m_syncing = true;
  m_frame->setValue(static_cast<float>(util::max(1, m_shown + 1)));
  m_syncing = false;
  if (m_shown < 0) {
    m_image = {};
    m_status->setText(glacier::tr("No picture displayed."));
    return;
  }

  const auto& frame = frames.at(m_shown);
  m_image = m_load(frame.name);
  m_status->setText(m_image.isNull() ? glacier::trFormat("Missing picture: {}", frame.name)
                                     : glacier::trFormat("Picture {} of {} · Command {} · {}", m_shown + 1, frames.size(), frame.row + 1, frame.name));
}

void CommonEventPreview::advance() {
  if (!m_playing) {
    return;
  }

  // Limit catch-up after a blocked window or a debugger stop.
  const auto now = Clock::now();
  const std::chrono::duration<double> elapsed = now - m_last;
  m_last = now;
  m_fraction += util::clamp(elapsed.count(), 0., MAX_CATCH_UP_SECONDS) * TICKS_PER_SECOND * (m_fast->isChecked() ? 2. : 1.);
  while (m_fraction >= 1) {
    m_playback.tick();
    --m_fraction;
  }

  if (m_playback.current() != m_shown) {
    updatePicture();
  }
}

void CommonEventPreview::layout(glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  m_viewport = viewport;
  layoutIn(viewport, {.width = util::max(640.F, viewport.width * .5F), .height = 900});
  m_form->setGeometry(contentsRect().inset({.left = 12, .top = 10, .right = 12, .bottom = 6}));
  m_box.layout(m_footer->geometry(), m_buttons, {m_limitations});
}

void CommonEventPreview::handle(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (handleMove(event, m_viewport)) {
    layout(m_viewport);
    return;
  }

  m_pointer.update(event);
  if (m_panel->isVisible()) {
    if (event.type == FocusLost || event.type == MouseLeave) {
      m_table->clearHover();
    }

    if (event.type == MouseWheel && m_table->geometry().contains(m_pointer.position)) {
      m_table->handleWheel(event.y, m_pointer.position);
      return;
    }

    if (handleViewScrollBars(event, {m_table})) {
      return;
    }
  }

  // Commit the focused variable before selecting a different input and rebinding its editor.
  const bool handled = m_form->handleEvent(event);
  if (m_panel->isVisible() && event.type == MouseDown && event.button == 1) {
    m_table->handleClick({.x = event.x, .y = event.y}, event.clicks);
  }

  if (event.type == MouseMove && m_panel->isVisible()) {
    m_table->handleMouseMove({.x = event.x, .y = event.y});
  }

  if (!handled && event.type == KeyEscape) {
    reject();
  } else if (!handled && event.type == KeyEnter) {
    accept();
  }
}

void CommonEventPreview::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  advance();
  const auto viewport = renderer.currentClipRect();
  layout(viewport);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
  glacier::Dialog::render(renderer, theme);
  const auto bounds = m_picture->geometry();
  if (bounds.width <= 0 || bounds.height <= 0) {
    return;
  }

  renderer.drawRectFilled(bounds, theme.palette.base);
  if (!m_image.isNull()) {
    const auto sourceWidth = static_cast<float>(m_image.width());
    const auto sourceHeight = static_cast<float>(m_image.height());
    const float scale = util::min(1.F, util::min(bounds.width / sourceWidth, bounds.height / sourceHeight));
    const float width = sourceWidth * scale;
    const float height = sourceHeight * scale;
    renderer.drawImage({.x = bounds.x + ((bounds.width - width) * .5F), .y = bounds.y + ((bounds.height - height) * .5F), .width = width, .height = height}, m_image);
  }
}
} // namespace editor
