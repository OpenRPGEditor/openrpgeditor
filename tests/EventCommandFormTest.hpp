#pragma once

#include "Editor/Map/Commands/EventCommandDialog.hpp"

inline bool testEventCommandForm() {
  using namespace glacier;
  using Json = nlohmann::ordered_json;
  constexpr Rect wide{0, 0, 1024, 768};
  constexpr Rect compact{0, 0, 440, 245};
  editor::EventCommandDialog form;
  form.open({{"code", 311}, {"parameters", {0, 1, 0, 0, 9, false}}, {"extension", 7}});
  form.layout(wide);
  auto* source = dynamic_cast<ComboBox*>(form.findChild("field0"));
  auto* amount = dynamic_cast<SpinBox*>(form.findChild("field4"));
  auto* knockout = dynamic_cast<CheckBox*>(form.findChild("field5"));
  auto* fields = dynamic_cast<TableView*>(form.findChild("fields"));
  if (!source || !amount || !knockout || !fields || fields->isVisible() || source->geometry().height <= 0 || amount->geometry().y <= source->geometry().bottom())
    return false;
  amount->setValue(42);
  knockout->click();
  source->setCurrentIndex(1);
  const Json changed = {{"code", 311}, {"parameters", {1, 1, 0, 0, 42, true}}, {"extension", 7}};
  if (form.command() != changed)
    return false;

  form.layout(compact);
  if (!fields->isVisible() || fields->rowCount() != 6 || amount->isVisible() || fields->geometry().height < 20)
    return false;
  fields->setSelectedRow(4);
  form.layout(wide);
  if (form.findChild("field4") != amount || amount->value() != 42 || form.command() != changed)
    return false;

  // A locale change rebuilds choices and labels without editing the command.
  auto& translator = translations();
  const bool pseudo = translator.pseudoTranslationEnabled();
  translator.setPseudoTranslationEnabled(!pseudo);
  form.layout(wide);
  translator.setPseudoTranslationEnabled(pseudo);
  form.layout(wide);
  if (form.command() != changed || !knockout->isChecked())
    return false;
  form.open({{"code", 111}, {"parameters", {0, 1, 0}}}, true);
  form.layout(wide);
  auto* branch = dynamic_cast<CheckBox*>(form.findChild("createElseBranch"));
  if (!branch || !branch->isVisible() || !form.wantsElseBranch() || amount->isVisible())
    return false;
  branch->click();
  if (form.wantsElseBranch())
    return false;
  form.open({{"code", 101}, {"parameters", {"Actor", 1, 0, 2}}}, false, "First\nSecond");
  form.layout(wide);
  auto* face = dynamic_cast<SpinBox*>(form.findChild("faceIndex"));
  auto* dialogue = dynamic_cast<ScriptEditor*>(form.findChild("dialogue"));
  auto* name = dynamic_cast<ScriptEditor*>(form.findChild("speaker"));
  auto* batch = dynamic_cast<CheckBox*>(form.findChild("batch"));
  auto* position = dynamic_cast<ComboBox*>(form.findChild("position"));
  auto* preview = dynamic_cast<PushButton*>(form.findChild("preview"));
  auto* ok = dynamic_cast<PushButton*>(form.findChild("ok"));
  if (!face || !dialogue || !name || !batch || !position || !preview || !ok || name->parentWidget()->isVisible() || dialogue->text() != "First\nSecond")
    return false;
  face->setValue(5);
  position->setCurrentIndex(1);
  dialogue->setText("A\nB\nC\nD\nE");
  if (ok->isEnabled() || form.command()["parameters"] != Json::array({"Actor", 5, 0, 1}))
    return false;
  batch->click();
  preview->click();
  if (!ok->isEnabled() || dialogue->isVisible() || !form.batchEntry())
    return false;
  preview->click();
  preview->click();
  if (!dialogue->isVisible() || form.dialogue() != "A\nB\nC\nD\nE")
    return false;
  form.setMZ(true);
  form.open({{"code", 101}, {"parameters", {"Actor", 1, 0, 2, "Hero"}}});
  form.layout(wide);
  if (!name->parentWidget()->isVisible() || name->text() != "Hero" || form.batchEntry() || !form.dialogue().empty())
    return false;
  name->setText("New hero");
  if (form.command()["parameters"][4] != "New hero")
    return false;
  form.setMZ(false);
  form.open({{"code", 230}, {"parameters", {60}}});
  form.layout(wide);
  auto* frames = dynamic_cast<SpinBox*>(form.findChild("number0"));
  if (!frames || !frames->isVisible() || frames->value() != 60 || branch->isVisible() || fields->isVisible())
    return false;
  frames->setValue(30);
  return form.command()["parameters"] == Json::array({30});
}
