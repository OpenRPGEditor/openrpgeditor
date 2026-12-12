#pragma once
#include "Database/System.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Events/ReferenceSearch.hpp"

#include <functional>

class DBMappingsTab final : public IDBCoreEditorTab<DBMappingsTab> {
public:
  bool isUnicodeFormatting(const std::string& text);
  void draw() override;
  void drawVariables();
  void drawSwitches();
  void drawCommons();
  static std::string_view GetFormattingHelpText() { return trNOOP("Reference updating does not support:\n- Ranges\n- Data without game constants\nThese must be updated manually."); }

  [[nodiscard]] std::string tabName() const override { return tr("Data Sorting"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;
  bool isExperimental() const override { return true; }

  bool isReady() const override { return !!Database::instance()->system; }

  bool isInitialized() const override { return m_system; }

  void initialize() override {
    if (!isReady()) {
      return;
    }

    m_system = &Database::instance()->system.value();
    m_switch_string = m_system->switche(m_selectedSwitch);
    m_variable_string = m_system->variable(m_selectedVariable);
    m_unicodes = getUnicodeFormatters();
  }

private:
  void drawNameEditor(const char* id, std::string& name, bool enabled, const std::function<void(const std::string&)>& setName);
  void drawChangeMaximumDialog();

  System* m_system{};
  int m_selectedVariable{0};
  int m_selectedSwitch{0};
  int m_selectedCommon{0};
  int m_selectedTab{0};

  std::string m_switch_string;
  std::string m_variable_string;
  std::string m_common_string;

  ReferenceSearch reference_from;
  ReferenceSearch reference_to;

  std::vector<int> m_reference_left{};
  std::vector<int> m_reference_right{};

  enum class MaximumKind {
    Switches,
    Variables,
  };
  ModalDialog m_maximumDialog{"mappings_change_maximum", 30, 4};
  bool m_maximumDialogOpen{false};
  MaximumKind m_maximumKind{MaximumKind::Switches};
  int m_editMaximum{0};
  int m_selectedUnicode{0};
  std::vector<std::string_view> m_unicodes;
};