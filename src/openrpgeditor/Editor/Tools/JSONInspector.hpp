#pragma once
#include "Editor/Dialogs/IDialogController.hpp"

#include <nlohmann/json.hpp>
#include <utility>

class JSONInspector final {
public:
  bool openFile(const std::filesystem::path& toInspect);
  [[nodiscard]] bool saveFile(const std::filesystem::path& toSave = {}, int indent=4) const;
  void closeFile(bool promptSave);

  [[nodiscard]] bool isOpen() const { return m_open; }
  [[nodiscard]] bool isConfirmed() const { return m_confirmed; }
  void setOpen(const bool open = true) {
    m_open = open;
    m_confirmed = false;
  }

  void accept() {
    m_open = false;
    m_confirmed = true;
  }
  std::tuple<bool, bool> draw();

private:
  void DrawJsonPrimitive(const std::string& name, nlohmann::ordered_json& element);
  void DrawJsonContainer(const std::string& name, nlohmann::ordered_json& container);
  void DrawJsonElement(const std::string& name, nlohmann::ordered_json& element);
  bool m_confirmed{false};
  bool m_open{false};
  std::filesystem::path m_path{};
  nlohmann::ordered_json m_inspectedJson{};
  bool m_askForSave{false};
  std::string m_newKey;
  bool m_newKeyInvalid{true};
  nlohmann::ordered_json::value_t m_newType{};
  nlohmann::ordered_json* m_targetContainer{nullptr};
};
