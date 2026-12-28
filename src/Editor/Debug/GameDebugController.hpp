#ifndef ORE_GAME_DEBUG_CONTROLLER_HPP
#define ORE_GAME_DEBUG_CONTROLLER_HPP

#include "Editor/App/ButtonInput.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace editor::debug {
class GameDebugController {
public:
  enum class Tab : std::uint8_t {
    Overview,
    Switches,
    Variables,
    Events,
    Console,
    Log,
  };

  struct Refresh {
    bool state{};
    bool values{};
    bool dump{};

    bool operator==(const Refresh&) const = default;
  };

  void requestRefresh() {
    m_queued = {.state = true, .values = true, .dump = m_wide};
  }

  void resetRefresh() {
    m_queued = {};
  }

  // A click during a poll needs one fresh response per stream after that poll completes.
  [[nodiscard]] Refresh takeRefresh(Refresh busy) {
    const Refresh ready{.state = m_queued.state && !busy.state, .values = m_queued.values && !busy.values, .dump = m_queued.dump && !busy.dump};
    m_queued.state = m_queued.state && busy.state;
    m_queued.values = m_queued.values && busy.values;
    m_queued.dump = m_queued.dump && busy.dump;
    return ready;
  }

  using Buttons = std::array<glacier::AbstractButton*, 6>;

  void bind(glacier::TabWidget& compact, glacier::TabWidget& side, glacier::TabWidget& output, Buttons buttons) {
    m_compact = &compact;
    m_side = &side;
    m_output = &output;
    m_buttons = buttons;
  }

  [[nodiscard]] Tab tab() const {
    return static_cast<Tab>(m_compact->currentIndex());
  }

  [[nodiscard]] static Tab propertyTab(int index) {
    return index == 0 ? Tab::Switches : Tab::Variables;
  }

  void selectProperty(int index) {
    m_compact->setCurrentIndex(magic_enum::enum_integer(propertyTab(index)));
  }

  void setWide(bool wide) {
    cancelPress();
    m_wide = wide;
    m_queued.dump = m_queued.dump && wide;
    if (wide) {
      if (tab() == Tab::Switches || tab() == Tab::Variables) {
        m_side->setCurrentIndex(tab() == Tab::Variables ? 1 : 0);
      } else if (tab() == Tab::Console || tab() == Tab::Log) {
        m_output->setCurrentIndex(tab() == Tab::Log ? 1 : 0);
      }

      selectProperty(m_side->currentIndex());
    }
  }

  void cancelPress() {
    for (auto* button : m_buttons) {
      button->setPressed(false);
    }
  }

  bool handle(const glacier::render::InputEvent& event, const glacier::Widget* focused, const glacier::Widget* log) {
    using enum glacier::render::InputEventType;
    if (event.type == KeyTab && event.control) {
      auto* tabs = m_compact;
      if (m_wide) {
        tabs = focused == m_output || focused == log ? m_output : m_side;
      }

      cancelPress();
      const int count = tabs->count();
      if (count == 0) {
        return false;
      }

      tabs->setCurrentIndex((tabs->currentIndex() + count + (event.shift ? -1 : 1)) % count);
      return true;
    }

    if (event.type == MouseDown && event.button == 1) {
      cancelPress();
    }

    return std::ranges::any_of(m_buttons, [&event](auto* button) {
      return handleButton(*button, event);
    });
  }

private:
  glacier::TabWidget* m_compact{};
  glacier::TabWidget* m_side{};
  glacier::TabWidget* m_output{};
  Buttons m_buttons{};
  bool m_wide{};
  Refresh m_queued;
};
} // namespace editor::debug

#endif
