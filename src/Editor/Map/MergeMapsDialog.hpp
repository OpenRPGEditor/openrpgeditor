#ifndef ORE_MERGE_MAPS_DIALOG_HPP
#define ORE_MERGE_MAPS_DIALOG_HPP

#include "Database/MapMergeBounds.hpp"
#include "Database/MapPlacement.hpp"
#include "Editor/Map/MapPieceViewport.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Picker/ObjectPicker.hpp"

#include "Editor/Map/MergeEventController.hpp"
#include "Editor/Map/MergePlacementController.hpp"
#include "Editor/Map/MergeTilePreview.hpp"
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
#include "glacier/widgets/display/ToolTip.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/ListWidget.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace editor {
struct Project;
class MapTreeDocument;

class MergeMapsDialog final : public glacier::Dialog {
public:
  using Validator = std::function<bool(const std::vector<rpgm::MapPlacement>&, const std::string& name, std::string& message)>;

  MergeMapsDialog();
  [[nodiscard]] bool open(const Project& project, MapTreeDocument& document, int initialMapId);
  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  [[nodiscard]] std::vector<rpgm::MapPlacement> placements() const;
  [[nodiscard]] std::string name() const;
  void setValidator(Validator validator);

private:
  struct Part {
    rpgm::MapPlacement position;
    int width{}, height{};
    std::string badge;
    std::optional<MergeTilePreview> tiles;
    std::size_t overlapCount{};

    [[nodiscard]] rpgm::MapMergeBounds bounds() const {
      return rpgm::MapMergeBounds::from(position, width, height);
    }
  };

  struct View {
    glacier::Vec2 origin;
    float tile{};
    [[nodiscard]] glacier::Rect rect(const Part& part) const;
  };

  struct Drag {
    View view;
    glacier::Vec2 start;
    rpgm::MapPlacement original;
  };

  [[nodiscard]] std::string eventLabel(const MergeEventController::Entry& entry) const;
  void showEvent();
  void refreshEvents();
  void assignSlot(int destination);
  void choose();
  bool add(int id);
  void remove();
  void select(int row);
  void moveTo(int column, int rowOffset);
  void update();
  void message(std::string text);
  void confirm();
  void placeControls();
  [[nodiscard]] View view() const;
  [[nodiscard]] int hit(glacier::Vec2 point) const;
  void paintPreview(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  bool handleDrag(const glacier::render::InputEvent& event);
  void previewOffset();

  glacier::JsonLayout* m_form{};
  glacier::LineEdit* m_name{};
  glacier::ListWidget* m_list{};
  glacier::PushButton* m_add{};
  glacier::PushButton* m_remove{};
  glacier::PushButton* m_event{};
  glacier::SpinBox* m_slot{};
  glacier::PushButton* m_assign{};
  glacier::PushButton* m_auto{};
  MergeEventController m_events;
  bool m_choosingEvent{};
  glacier::SpinBox* m_x{};
  glacier::SpinBox* m_y{};
  glacier::Label* m_preview{};
  glacier::Label* m_settings{};
  glacier::Label* m_status{};
  glacier::Label* m_dimensions{};
  glacier::Widget* m_buttonRow{};
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::DialogButtonBox m_box;
  glacier::ToolTip m_tips;
  ObjectPicker m_picker;
  ObjectPicker::Objects m_catalog;
  MapTreeDocument* m_document{};
  MapTiles m_tiles;
  int m_tileset{};
  std::vector<Part> m_parts;
  MergePlacementController m_placement;
  std::optional<Drag> m_drag;
  MapPieceViewport m_canvas;
  glacier::Vec2 m_pointer{.x = -1, .y = -1};
  Validator m_validator;
  glacier::MultiLineLabel* m_warnings{};
  std::string m_warning;
  bool m_syncing{};
#if __has_include("glacier/core/LayoutDirection.hpp")
  bool m_rtl{};
#endif
  bool m_ready{};
};
} // namespace editor

#endif
