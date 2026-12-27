#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/App/Translation.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/GameConstants.hpp"
#include "Editor/Database/GameConstantsController.hpp"
#include "glacier/Glacier.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/GameConstants.ui.hpp"
#endif
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include <cstddef>
#include <utility>
#include <vector>

namespace editor {
struct GameConstants::Impl {
  using Entry = GameConstantsController::Entry;

  GameConstantsController controller;
  DatabasePages& pages;
  glacier::JsonLayout* form;
  glacier::TabWidget* tabs{};
  glacier::TableView* table{};
  glacier::LineEdit* alias{};
  std::vector<Entry> rows;
  bool adding{};
  bool updating{};
  glacier::Vec2 pointer{};
  glacier::ScopedConnection translation;

  template <class T>
  T* get(std::string_view id) const {
    return dynamic_cast<T*>(form->widget(id));
  }

  const constants::Group& group() const {
    return constants::GROUPS[tabs->currentIndex()];
  }

  void status(std::string text) {
    get<glacier::Label>("summary")->setText(std::move(text));
  }

  explicit Impl(GameConstants& owner, DatabasePages& data)
  : controller(data)
  , pages(data)
  , form(owner.emplaceChild<glacier::JsonLayout>()) {
    glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
    if (!form->load(glacier::generated::GAME_CONSTANTS, diagnostics)) {
      return;
    }
#else
    const auto bytes = glacier::Resource::read(":/assets/layouts/GameConstants.json");
    if (!bytes || !form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
      return;
    }
#endif
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(*form, "GameConstants");
#endif
    tabs = get<glacier::TabWidget>("sections");
    table = get<glacier::TableView>("entries");
    alias = get<glacier::LineEdit>("alias");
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

    get<glacier::CheckBox>("generateJS")->toggled.connect([this](bool on) {
      if (!updating && controller.active() && !controller.setAutomatic(on)) {
        updating = true;
        get<glacier::CheckBox>("generateJS")->setChecked(controller.automatic());
        updating = false;
        status(pages.error());
      }
    });

    get<glacier::PushButton>("generate")->clicked.connect([this] {
      status(pages.generateConstants() ? glacier::tr("Generated Constants.js.") : pages.error());
    });

    get<glacier::PushButton>("save")->clicked.connect([this] {
      status(pages.saveConstants() ? glacier::tr("Saved Constants.json.") : pages.error());
    });

    get<glacier::PushButton>("apply")->clicked.connect([this] {
      commit(false);
    });

    get<glacier::PushButton>("remove")->clicked.connect([this] {
      commit(true);
    });

    get<glacier::PushButton>("add")->clicked.connect([this] {
      adding = !adding;
      rebuild();
    });

    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });
  }

  const Entry* selected() const {
    const int row = table->selectedRow();
    return row >= 0 && std::cmp_less(row, rows.size()) ? &rows.at(static_cast<std::size_t>(row)) : nullptr;
  }

  void select() {
    const auto* entry = selected();
    alias->setEnabled(entry);
    alias->setText(entry ? entry->alias : "");
    get<glacier::PushButton>("apply")->setEnabled(entry);
    get<glacier::PushButton>("remove")->setEnabled(entry && !adding);
  }

  void commit(bool remove) {
    const auto* entry = selected();
    if (entry == nullptr || !controller.active() || (adding && remove)) {
      return;
    }

    using Result = GameConstantsController::Result;
    switch (controller.commit(*entry, alias->text(), adding, remove)) {
    case Result::Applied:
      adding = false;
      rebuild(remove ? 0 : entry->id);
      break;
    case Result::Stale:
      refresh();
      status(glacier::tr("The constant changed. Review the updated list and try again."));
      break;
    case Result::Duplicate:
      status(glacier::tr("This ID or alias is already exported."));
      break;
    case Result::Invalid:
      status(glacier::tr("Use letters A–Z, numbers, underscores or $ in aliases."));
      break;
    case Result::Failed:
      status(pages.error());
      break;
    }
  }

  void refresh() {
    if (tabs == nullptr || !controller.active()) {
      return;
    }

    adding = false;
    for (size_t i = 0; i < constants::GROUPS.size(); ++i) {
      tabs->setTabText(i, glacier::tr(constants::GROUPS[i].title));
    }

    controller.load(group());
    updating = true;
    get<glacier::CheckBox>("generateJS")->setChecked(controller.automatic());
    table->setHeaders({glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Alias")});
    updating = false;
    rebuild();
  }

  void rebuild(int target = 0) {
    if (tabs == nullptr || !controller.active()) {
      return;
    }

    updating = true;
    table->clearRows();
    rows = controller.rows(adding, glacier::tr("Missing record"));
    int selection = 0;
    for (const auto& entry : rows) {
      if (entry.id == target) {
        selection = table->rowCount();
      }

      table->addRow({entry.number, entry.name, entry.alias});
    }

    status(adding ? glacier::tr("Select a record and apply its alias to add it.") : glacier::trFormat("Constants.js prefix: {}", group().prefix));
    get<glacier::PushButton>("add")->setText(adding ? glacier::tr("Cancel") : glacier::tr("Add"));
    table->setSelectedRow(rows.empty() ? -1 : selection);
    if (!rows.empty()) {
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
    const auto* entry = m->selected();
    m->rebuild(entry != nullptr ? entry->id : 0);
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
    m->pointer = {event.x, event.y};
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
    bool handled = table->handleClick(m->pointer, event.clicks);
    for (auto* widget : glacier::FocusChain(*m->form).tabStops()) {
      widget->setFocused(widget == (event.clicks > 1 ? static_cast<glacier::Widget*>(m->alias) : table));
    }

    return handled;
  }

  if (event.type == KeyEscape && m->adding) {
    m->adding = false;
    m->rebuild();
    return true;
  }

  if (event.type == KeyEnter && m->alias->isFocused()) {
    m->commit(false);
    return true;
  }

  if (table->isFocused()) {
    if (event.type == KeyDelete && !m->adding) {
      m->commit(true);
      return true;
    }

    if (event.type == KeyUp || event.type == KeyDown) {
      int next = table->selectedRow() + (event.type == KeyUp ? -1 : 1);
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
  }
}
} // namespace editor
