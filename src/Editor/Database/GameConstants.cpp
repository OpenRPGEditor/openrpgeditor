#include "Editor/Database/GameConstants.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/GameConstants.ui.hpp"
#include "Editor/Database/GameConstantsController.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
struct GameConstants::Impl {
  GameConstantsController controller;
  glacier::JsonLayout* form;
  glacier::TabWidget* tabs{};
  glacier::TableView* table{};
  glacier::LineEdit* alias{};
  glacier::Label* summary{};
  glacier::CheckBox* automatic{};
  glacier::PushButton* apply{};
  glacier::PushButton* remove{};
  glacier::PushButton* add{};
  bool updating{};
  glacier::Vec2 pointer{};
  glacier::ScopedConnection translation;

  [[nodiscard]] const constants::Group& group() const {
    return constants::GROUPS.at(static_cast<std::size_t>(tabs->currentIndex()));
  }

  void status(std::string text) const {
    summary->setText(std::move(text));
  }

  explicit Impl(GameConstants& owner, DatabasePages& data)
  : controller(data)
  , form(owner.emplaceChild<glacier::JsonLayout>()) {
    FormBindings bindings(*form, "GameConstants");
    if (!bindings.load<glacier::generated::GAME_CONSTANTS>()) {
      return;
    }

    glacier::PushButton* generate{};
    glacier::PushButton* save{};
    bindings.bind(tabs, "sections");
    bindings.bind(table, "entries");
    bindings.bind(alias, "alias");
    bindings.bind(summary, "summary");
    bindings.bind(automatic, "generateJS");
    bindings.bind(generate, "generate");
    bindings.bind(save, "save");
    bindings.bind(apply, "apply");
    bindings.bind(remove, "remove");
    bindings.bind(add, "add");
    if (!bindings.valid()) {
      tabs = nullptr;
      table = nullptr;
      return;
    }

    for (const auto& item : constants::GROUPS) {
      tabs->addTab(glacier::tr(item.title));
    }

    tabs->setScrollButtonsVisible(true);
    tabs->currentChanged.connect([this](int) {
      refresh();
    });

    table->setColumnsResizable(true);
    table->setFirstColumnWidth(80);
    table->rowSelected.connect([this](int) {
      if (!updating) {
        select();
      }
    });

    automatic->toggled.connect([this](bool on) {
      if (!updating && controller.active() && !controller.setAutomatic(on)) {
        updating = true;
        automatic->setChecked(controller.automatic());
        updating = false;
        status(controller.error());
      }
    });

    generate->clicked.connect([this] {
      status(controller.generate() ? glacier::tr("Generated Constants.js.") : controller.error());
    });

    save->clicked.connect([this] {
      status(controller.save() ? glacier::tr("Saved Constants.json.") : controller.error());
    });

    alias->textChanged.connect([this](std::string_view text) {
      if (!updating) {
        validate(text);
      }
    });

    apply->clicked.connect([this] {
      commit(false);
    });

    remove->clicked.connect([this] {
      commit(true);
    });

    add->clicked.connect([this] {
      controller.toggleAdd();
      rebuild();
    });

    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });
  }

  void validate(std::string_view text) const {
    using Result = GameConstantsController::Result;
    const int row = table->selectedRow();
    const auto result = controller.checkAlias(row, text);
    // A stale selection must still reach commit so it can refresh the view.
    apply->setEnabled(row >= 0 && result != Result::Invalid && result != Result::Duplicate);
    if (result == Result::Invalid) {
      status(glacier::tr("Use letters A–Z, numbers, underscores or $ in aliases."));
    } else if (result == Result::Duplicate) {
      status(glacier::tr("This ID or alias is already exported."));
    } else {
      status(controller.adding() ? glacier::tr("Select a record and apply its alias to add it.") : glacier::trFormat("Constants.js prefix: {}", group().prefix));
    }
  }

  void select() {
    const auto* entry = controller.select(table->selectedRow());
    alias->setEnabled(entry != nullptr);
    updating = true;
    alias->setText(entry != nullptr ? entry->alias : "");
    updating = false;
    validate(alias->text());
    remove->setEnabled(entry != nullptr && !controller.adding());
  }

  void commit(bool erase) {
    const int row = table->selectedRow();
    if (row < 0 || !controller.active() || (controller.adding() && erase)) {
      return;
    }

    using Result = GameConstantsController::Result;
    switch (controller.commit(row, alias->text(), erase)) {
    case Result::Applied:
      rebuild();
      break;
    case Result::Stale:
      refresh();
      status(glacier::tr("The constant changed. Review the updated list and try again."));
      break;
    case Result::Duplicate:
    case Result::Invalid:
      validate(alias->text());
      break;
    case Result::Failed:
      status(controller.error());
      break;
    }
  }

  void refresh() {
    if (tabs == nullptr || !controller.active()) {
      return;
    }

    for (std::size_t index = 0; index < constants::GROUPS.size(); ++index) {
      tabs->setTabText(static_cast<int>(index), glacier::tr(constants::GROUPS.at(index).title));
    }

    controller.load(group());
    updating = true;
    automatic->setChecked(controller.automatic());
    table->setHeaders({glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Alias")});
    updating = false;
    rebuild();
  }

  void rebuild() {
    if (tabs == nullptr || !controller.active()) {
      return;
    }

    updating = true;
    table->clearRows();
    const int selection = controller.rebuild(glacier::tr("Missing record"));
    for (const auto& entry : controller.rows()) {
      table->addRow({entry.number, entry.name, entry.alias});
    }

    add->setText(controller.adding() ? glacier::tr("Cancel") : glacier::tr("Add"));
    table->setSelectedRow(selection);
    if (selection >= 0) {
      table->scrollToRow(selection);
    }

    updating = false;
    select();
  }
};

GameConstants::GameConstants(DatabasePages& pages)
: m(std::make_unique<Impl>(*this, pages)) {}

GameConstants::~GameConstants() = default;

void GameConstants::refresh() {
  m->refresh();
}

void GameConstants::filter(std::string_view text, bool byName) {
  if (m->controller.filter(text, byName) && m->table != nullptr) {
    m->rebuild();
  }
}

void GameConstants::setGeometry(const glacier::Rect& bounds) {
  glacier::Widget::setGeometry(bounds);
  m->form->setGeometry(bounds);
}

bool GameConstants::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || m->tabs == nullptr || !m->controller.active()) {
    return false;
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m->pointer = {.x = event.x, .y = event.y};
  }

  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer)) {
    return false;
  }

  auto* table = m->table;
  if (m->tabs->handleEvent(event) || table->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseMove) {
    table->handleMouseMove(m->pointer);
  }

  if (event.type == MouseWheel && table->handleWheel(event.y, m->pointer)) {
    return true;
  }

  if (event.type == MouseDown && event.button == 1 && table->geometry().contains(m->pointer)) {
    const bool handled = table->handleClick(m->pointer, event.clicks);
    for (auto* widget : glacier::FocusChain(*m->form).tabStops()) {
      widget->setFocused(widget == (event.clicks > 1 ? static_cast<glacier::Widget*>(m->alias) : table));
    }

    return handled;
  }

  if (event.type == KeyEscape && m->controller.adding()) {
    m->controller.toggleAdd();
    m->rebuild();
    return true;
  }

  if (event.type == KeyEnter && m->alias->isFocused()) {
    if (m->apply->isEnabled()) {
      m->commit(false);
    }

    return true;
  }

  if (table->isFocused()) {
    if (event.type == KeyDelete && !m->controller.adding()) {
      m->commit(true);
      return true;
    }

    if (event.type == KeyUp || event.type == KeyDown) {
      const int next = table->selectedRow() + (event.type == KeyUp ? -1 : 1);
      if (next >= 0 && next < table->rowCount()) {
        table->setSelectedRow(next);
        table->scrollToRow(next);
      }

      return true;
    }
  }

  return m->form->handleEvent(event);
}

void GameConstants::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (isVisible() && m->tabs != nullptr && m->controller.active()) {
    m->form->render(renderer, theme);
    if (m->alias->isEnabled() && (m->alias->isFocused() || !m->apply->isEnabled())) {
      const auto color = m->apply->isEnabled() ? theme.palette.success : theme.palette.danger;
      renderer.drawRectBorder(m->alias->geometry(), color, theme.metrics.borderWidth * 2, theme.metrics.cornerRadius);
    }
  }
}
} // namespace editor
