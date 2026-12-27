#ifndef ORE_COMMAND_MENU_HPP
#define ORE_COMMAND_MENU_HPP

#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/Map/Commands/CommandController.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include <string>
#include <utility>

namespace editor {
class CommandMenu final : public glacier::MenuBar {
public:
  CommandMenu() {
    auto* menu = addMenu("");
    const auto add = [this, menu](CommandAction action, std::string shortcut) {
      auto* item = menu->emplaceChild<glacier::Action>("");
      item->setShortcut(std::move(shortcut));
      item->triggered.connect([this, action](bool) {
        requested.emit(action);
      });
      menu->addAction(item);
      return item;
    };

#ifdef __APPLE__
    const std::string modifier = "Cmd+";
#else
    const std::string modifier = "Ctrl+";
#endif
    m_insert = add(CommandAction::Insert, "Insert");
    m_edit = add(CommandAction::Edit, "Enter");
    m_cut = add(CommandAction::Cut, modifier + "X");
    m_copy = add(CommandAction::Copy, modifier + "C");
    m_paste = add(CommandAction::Paste, modifier + "V");
    m_delete = add(CommandAction::Delete, "Delete");
  }

  glacier::Signal<CommandAction> requested;

  void translate() const {
    m_insert->setText(glacier::tr("New…"));
    m_edit->setText(glacier::tr("Edit…"));
    m_cut->setText(glacier::tr("Cut"));
    m_copy->setText(glacier::tr("Copy"));
    m_paste->setText(glacier::tr("Paste"));
    m_delete->setText(glacier::tr("Delete"));
  }

  void prepare(const EventCommandEditor& model, const CommandController& controller, int row) const {
    translate();
    const bool canCopy = model.editable(controller.range(model, row)).first >= 0;
    const bool canRemove = model.editable(controller.range(model, row, true)).first >= 0;
    m_edit->setEnabled(!model.generated(row) && !model.insertionPoint(row));
    m_cut->setEnabled(canRemove);
    m_copy->setEnabled(canCopy);
    m_paste->setEnabled(::ClipboardManager::instance().has(::ClipboardManager::Kind::EventCommand));
    m_delete->setEnabled(canRemove);
  }

  static void popup(glacier::MenuBar& menu, const glacier::render::InputEvent& event, glacier::Rect target, glacier::Rect viewport) {
    const bool keyboard = event.type == glacier::render::InputEventType::KeyMenu;
    const float left = keyboard ? target.x : event.x;
    const float top = keyboard ? target.bottom() : event.y;
    const auto bounds = menu.dropdownRect(0);
    menu.setGeometry({
        .x = glacier::util::max(viewport.x, glacier::util::min(left, viewport.right() - bounds.width)) - (bounds.x - menu.geometry().x),
        .y = glacier::util::max(viewport.y, glacier::util::min(top, viewport.bottom() - bounds.height)),
        .width = 0,
        .height = 0,
    });
    menu.clearHover();
    if (keyboard) {
      menu.handleKey(event);
    } else {
      menu.setOpenMenuIndex(0);
    }
  }

  static bool dispatch(glacier::MenuBar& menu, const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    if (menu.openMenuIndex() < 0) {
      return false;
    }

    if (event.type == FocusLost) {
      menu.closeMenus();
      return false;
    }

    const glacier::Vec2 point{.x = event.x, .y = event.y};
    if (event.type == MouseDown) {
      if (event.button == 1) {
        menu.handleClick(point);
      } else {
        menu.closeMenus();
      }
    } else if (event.type == MouseMove) {
      menu.handleMouseMove(point);
    } else {
      menu.handleKey(event);
    }

    return true;
  }

private:
  glacier::Action* m_insert{};
  glacier::Action* m_edit{};
  glacier::Action* m_cut{};
  glacier::Action* m_copy{};
  glacier::Action* m_paste{};
  glacier::Action* m_delete{};
};
} // namespace editor

#endif
