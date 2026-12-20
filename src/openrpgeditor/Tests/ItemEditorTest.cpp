#include "Editor/Database/ItemEditor.hpp"
#include "glacier/Glacier.hpp"

#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
struct Temporary {
  fs::path file;
  ~Temporary() {
    std::error_code ec;
    fs::remove(file, ec);
  }
};
Json read(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return Json::parse(input, nullptr, false);
}
} // namespace
int main(int argc, char** argv) {
  using namespace glacier;
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec);
  if (ec)
    return 1;
  const auto file = temp / std::format("item-editor-{}.json", std::chrono::steady_clock::now().time_since_epoch().count());
  auto data = Json::parse(R"([null,{"id":1,"name":"Herb","price":2,"damage":{"formula":"a.atk","critical":false},"effects":[],"extra":99},null,{"id":3,"name":"Book"}])", nullptr, false);
  if (argc > 1)
    data = read(argv[1]);
  if (!data.is_array() || data.size() < 4 || !data[1].is_object())
    return 2;
  {
    std::ofstream output(file, std::ios::binary | std::ios::noreplace);
    if (!output)
      return 3;
    output << data.dump();
  }
  Temporary cleanup{file};
  editor::ItemEditor panel;
  panel.setGeometry({0, 0, 1040, 680});
  if (!panel.load(file) || panel.selectedId() != 1 || panel.isModified())
    return 4;
  auto* name = dynamic_cast<LineEdit*>(panel.findChild("name"));
  auto* price = dynamic_cast<SpinBox*>(panel.findChild("price"));
  auto* tree = dynamic_cast<TreeView*>(panel.findChild("itemProperties"));
  auto* apply = dynamic_cast<PushButton*>(panel.findChild("applyProperty"));
  auto* value = dynamic_cast<LineEdit*>(panel.findChild("propertyValue"));
  auto* add = dynamic_cast<PushButton*>(panel.findChild("addEffect"));
  auto* remove = dynamic_cast<PushButton*>(panel.findChild("removeEffect"));
  if (!name || !price || !tree || !apply || !value || !add || !remove)
    return 5;
  if (!panel.selectItem(3) || panel.selectedId() != 3 || panel.selectItem(0))
    return 6;
  panel.filter("0001:", false);
  if (panel.selectedId() != 1)
    return 7;
  panel.filter("", false);
  name->setText("Smoke test");
  price->setValue(414);
  if (!panel.canUndo() || !panel.isModified() || panel.name() != "Smoke test")
    return 8;
  panel.undo();
  if (!panel.canRedo() || price->value() == 414)
    return 9;
  panel.undo(true);
  if (price->value() != 414)
    return 10;
  auto* formula = dynamic_cast<LineEdit*>(panel.findChild("formula"));
  if (!formula || formula->geometry().width <= 0 || tree->geometry().y <= formula->geometry().bottom())
    return 11;
  formula->setText("a.atk * 2");
  if (formula->text() != "a.atk * 2")
    return 12;
  add->click();
  if (!remove->isEnabled())
    return 13;
  if (tree->rowCount() < 6)
    return 18;
  tree->setSelectedRow(4);
  value->setText("0.25");
  apply->click();
  if (tree->cellText(4, 1) != "0.25")
    return 19;
  remove->click();
  if (!panel.save() || panel.isModified())
    return 14;
  data[1]["name"] = "Smoke test";
  data[1]["price"] = 414;
  data[1]["damage"]["formula"] = "a.atk * 2";
  if (read(file) != data)
    return 15;
  panel.undo();
  panel.discard();
  if (panel.isModified() || panel.canUndo())
    return 16;
  name->setText("Conflicting");
  std::ofstream(file) << "[null]";
  if (panel.save() || panel.error().empty() || read(file).size() != 1)
    return 17;
  return 0;
}
