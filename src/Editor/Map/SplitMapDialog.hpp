#ifndef ORE_SPLIT_MAP_DIALOG_HPP
#define ORE_SPLIT_MAP_DIALOG_HPP

#include "Database/MapMergeBounds.hpp"
#include "Editor/Map/MapPieceViewport.hpp"
#include "Editor/Map/MapSplit.hpp"
#include "Editor/Map/MergeTilePreview.hpp"
#include "Editor/Map/SplitMapController.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/SpinBox.hpp"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
class MapTreeDocument;

class SplitMapDialog final : public glacier::Dialog {
public:
  using Validator = std::function<bool(const std::vector<MapSplit::Rect>&, std::string&)>;
  SplitMapDialog();
  bool open(MapTreeDocument& document, int id);

  void setValidator(Validator validator) {
    m_validator = std::move(validator);
  }

  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  using Mode = SplitMapController::Mode;
  using Point = SplitMapController::Point;

  void select(Mode mode);
  void axis(bool vertical);
  void reset();
  void update();
  void confirm();
  void message(const std::string& text);
  void place();
  void syncGrid();
  [[nodiscard]] Point point(bool rounded) const;
  [[nodiscard]] int closest(bool vertical) const;
  [[nodiscard]] bool inside() const;
  void press(int button);
  glacier::JsonLayout* m_form{};
  glacier::PushButton *m_cuts{}, *m_grid{}, *m_boxes{}, *m_fit{}, *m_reset{}, *m_vertical{}, *m_horizontal{};
  glacier::SpinBox *m_columns{}, *m_rows{};
  glacier::Label *m_preview{}, *m_status{}, *m_summary{};
  glacier::Widget* m_footer{};
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::DialogButtonBox m_box;
  Validator m_validator;
  MapPieceViewport m_canvas;
  rpgm::MapMergeBounds m_bounds;
  MapTiles m_tiles;
  std::optional<MergeTilePreview> m_image;
  Mode m_mode{Mode::Cuts};
  bool m_ready{}, m_verticalAxis{};
  int m_width{}, m_height{};
  SplitMapController m_split;
  glacier::Vec2 m_pointer{.x = -1, .y = -1};
  glacier::MultiLineLabel* m_warnings{};
  std::string m_warning;
};
} // namespace editor

#endif
