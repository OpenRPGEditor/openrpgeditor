#pragma once
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Map/RegionOverlay.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"

#include <array>

namespace editor {
class RegionTools {
public:
  explicit RegionTools(RegionOverlay& overlay);

  [[nodiscard]] bool ready() const {
    return m_ready;
  }

  [[nodiscard]] glacier::JsonLayout& widget() {
    return m_form;
  }

  [[nodiscard]] float heightForWidth(float width);
  [[nodiscard]] bool handleShortcut(const glacier::render::InputEvent& event);
  void reset();
  void setPolygon(bool active);
  void setRegion(int id, const RegionDefinitions& regions);
  glacier::Signal<> defineRequested;
  glacier::Signal<bool> polygonChanged;

private:
  struct Shortcut {
    glacier::Key key{};
    glacier::AbstractButton* button{};
  };

  std::array<Shortcut, 6> m_shortcuts{};
  RegionOverlay& m_overlay;
  glacier::JsonLayout m_form;
  glacier::Widget* m_controls{};
  std::array<glacier::Size, 7> m_hints{};
  float m_width{-1};
  float m_height{};
  int m_columns{};
  glacier::CheckBox *m_polygon{}, *m_isolate{}, *m_ids{}, *m_names{}, *m_edges{};
  glacier::Label* m_selected{};
  glacier::PushButton* m_define{};
  bool m_ready{};
  bool m_updating{};
};
} // namespace editor
