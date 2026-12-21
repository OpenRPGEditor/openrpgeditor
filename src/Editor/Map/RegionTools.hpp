#pragma once
#include "Editor/Map/RegionOverlay.hpp"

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

  void setPolygon(bool active);
  void setRegion(int id, const RegionDefinitions& regions);
  glacier::Signal<> defineRequested;
  glacier::Signal<bool> polygonChanged;

private:
  RegionOverlay& m_overlay;
  glacier::JsonLayout m_form;
  glacier::CheckBox *m_polygon{}, *m_isolate{}, *m_ids{}, *m_names{}, *m_edges{};
  glacier::Label* m_selected{};
  glacier::PushButton* m_define{};
  bool m_ready{};
  bool m_updating{};
};
} // namespace editor
