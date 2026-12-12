#include "Editor/App/Managers/SettingsManager.hpp"


SettingsManager& SettingsManager::instance() {
  static SettingsManager instance;
  return instance;
}