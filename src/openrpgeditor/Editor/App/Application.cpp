#include "Editor/App/Application.hpp"
#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#include "Editor/App/MainWindow.hpp"

#include "Editor/App/ProjectInfo.hpp"

#include "Editor/App/Resources.hpp"
#include "Editor/App/Window.hpp"
#include "Editor/Project/Sound.hpp"
#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"
#include "Editor/Scripting/ScriptEngine.hpp"
#include "misc/freetype/imgui_freetype.h"
#include "Utils/Log.hpp"

#include "Database/Serializable/FileQueue.hpp"
#include "Editor/App/FirstBoot/ExperimentalWarning.hpp"
#include "Editor/App/FirstBoot/ProjectLocationPage.hpp"
#include "Editor/App/FirstBoot/RPGMakerLocationAndVersionPage.hpp"
#include "Editor/App/FirstBoot/UISettingsPage.hpp"
#include "Editor/App/FirstBoot/WelcomePage.hpp"
#include "Editor/Widgets/ImGuiExt/DockLayout.hpp"
#include "Editor/Widgets/ImGuiExt/ToolBar.hpp"
#include "Editor/Scripting/Bindings.hpp"
#include "Utils/JavaMath.hpp"

#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlgpu3.h>
#include "IconsFontAwesome6.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>
#include <iostream>
#include <libcpuid/libcpuid.h>
#include <memory>
#include <moloader/moloader.hpp>
#include <SDL3/SDL.h>
#include <utility>

#include "Editor/App/ApplicationTheme.hpp"
#include "Editor/App/Managers/ArchiveManager.hpp"
#include "Editor/App/Managers/SettingsManager.hpp"
#include "Editor/App/Managers/DownloadManager.hpp"

#include "orei18n.hpp"
#include <string>

namespace App {
constexpr auto kSettingsFilename = "config.json"sv;
Application* APP = nullptr;
void Application::loadSettings() { (void)SettingsManager::instance().load(m_userConfigPath / kSettingsFilename); }

Application::Application() {
  const auto curlocale = std::locale("en_US.UTF-8");
  std::cout << "System locale: " << curlocale.name() << std::endl;
  std::locale::global(curlocale);
  if (!cpuid_present()) {
    std::cerr << "CPU does not support this CPU" << std::endl;
  } else {
    std::cout << magic_enum::enum_name<cpu_vendor_t>(cpuid_get_vendor()) << std::endl;
  }
#if !defined(WIN32) && !defined(APPLE)
  // We want the compositor to be enabled
  SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
  /* TODO This needs fixes before we can switch to wayland, for now force x11 */
  // SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland");
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
#endif

  const unsigned int init_flags{SDL_INIT_VIDEO | SDL_INIT_GAMEPAD};
  if (!SDL_Init(init_flags)) {
    APP_ERROR("Error: {}\n", SDL_GetError());
    m_exitStatus = ExitStatus::Failure;
  }
  // Not having sound isn't a reason not to start
  AudioDevice::initialize();

  const char* conf_path = SDL_GetPrefPath(COMPANY_NAMESPACE, APP_NAME);
  m_userConfigPath = std::string{conf_path};
  SDL_free((void*)conf_path);
  // librpgm and the editor log to the one file, beginning with what they logged before now
  Log::openFile(m_userConfigPath / "ore.log");

  Math::seed(1);
  Math::use2kRandom(true);

  loadSettings();
  const auto locale = SettingsManager::instance().getValue("locale", curlocale.name());
  APP_DEBUG("User config path: {}", m_userConfigPath.generic_string());
  moloader::load(m_userConfigPath / "locales" / (locale + ".mo"));

  m_renderer = std::make_unique<Renderer>();
  if (!m_renderer->isValid()) {
    APP_FATAL("Failed to initialize the renderer");
    m_exitStatus = ExitStatus::Failure;
  }

  auto settings = SettingsManager::instance().getValue<Window::Settings>("window", {});
  settings.title = kApplicationTitle;
  m_window = std::make_unique<Window>(settings, *m_renderer);
  APP = this;
  if (!ScriptEngine::instance().initialize()) {
    APP_FATAL("Failed to initialize script manager");
    abort();
  }
  EditorPluginManager::instance().initialize();
}

Application::~Application() {
  if (m_pausedContext) {
    ImGuiContext* editorContext = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(m_pausedContext);
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(m_pausedContext);
    ImGui::SetCurrentContext(editorContext);
    m_pausedContext = nullptr;
  }
  ImGui_ImplSDLGPU3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImPlot::DestroyContext();
  ImGui::DestroyContext();

  // Anything holding GPU resources has to go before the device does
  m_firstBootWizard.reset();
  m_mainWindow.reset();
  m_window.reset();
  m_renderer.reset();
  AudioDevice::shutdown();
  SDL_Quit();
}

void Application::updateScale() {
  ImGui::GetStyle() = ImGuiStyle();
  updateGuiColors();

  ImGuiStyle& style = ImGui::GetStyle();

  // General window settings
  style.WindowPadding = ImVec2(6, 6);
  style.WindowRounding = 3.f;
  style.FrameRounding = 3.f;
  style.ScrollbarRounding = 3.f;
  style.GrabRounding = 3.f;
  style.TabRounding = 3.f;
  style.WindowBorderSize = 1.f;
  style.FrameBorderSize = 1.0f;
  style.PopupBorderSize = 1.0f;
  style.PopupRounding = 3.f;

  // Additional styles
  style.FramePadding = ImVec2(4.0f, 3.f);
  style.ItemSpacing = ImVec2(4.0f, 3.f);
  style.IndentSpacing = 10.0f;
  style.ScrollbarSize = 12.f;
  style.ScaleAllSizes(SettingsManager::instance().getValue("uiScale", 1.f));
  // style.CurveTessellationTol = 0.1f;
  // style.CircleTessellationMaxError = 0.1f;
}

/* TODO: Convert the fallback style to a custom theme */
void Application::updateGuiColors() {
  return;
  ImGuiStyle& style = ImGui::GetStyle();
  ImVec4* colors = style.Colors;

  const auto theme = SDL_GetSystemTheme();

  if (theme == SDL_SYSTEM_THEME_DARK) {
    // Setting the colors
    colors[ImGuiCol_Text] = ImVec4(0.95f, 0.95f, 0.95f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.13f, 0.13f, 0.13f, 1.00f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.18f, 0.18f, 0.18f, 1.f);
    colors[ImGuiCol_Border] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.25f, 0.25f, 0.25f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.15f, 0.15f, 0.15f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.25f, 0.25f, 0.25f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);

    // Accent colors changed to darker olive-green/gray shades
    colors[ImGuiCol_CheckMark] = ImVec4(0.45f, 0.45f, 0.45f, 1.00f);        // Dark gray for check marks
    colors[ImGuiCol_SliderGrab] = ImVec4(0.45f, 0.45f, 0.45f, 1.00f);       // Dark gray for sliders
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.50f, 0.50f, 0.50f, 1.00f); // Slightly lighter gray when active
    colors[ImGuiCol_Button] = ImVec4(0.25f, 0.25f, 0.25f, 1.00f);           // Button background (dark gray)
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);    // Button hover state
    colors[ImGuiCol_ButtonActive] = ImVec4(0.35f, 0.35f, 0.35f, 1.00f);     // Button active state
    colors[ImGuiCol_Header] = ImVec4(0.40f, 0.40f, 0.40f, 1.00f);           // Dark gray for menu headers
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.35, 0.35, 0.35, 1.00f);       // Slightly darker on hover
    colors[ImGuiCol_HeaderActive] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);     // Darker gray when active
    colors[ImGuiCol_Separator] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);        // Separators in dark gray
    colors[ImGuiCol_SeparatorHovered] = ImVec4(0.35f, 0.35f, 0.35f, 1.00f);
    colors[ImGuiCol_SeparatorActive] = ImVec4(0.40f, 0.40f, 0.40f, 1.00f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.45f, 0.45f, 0.45f, 1.00f); // Resize grips in dark gray
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.55f, 0.55f, 0.55f, 1.00f);
    colors[ImGuiCol_Tab] = ImVec4(0.18f, 0.18f, 0.18f, 1.00f);        // Tabs background
    colors[ImGuiCol_TabHovered] = ImVec4(0.40f, 0.40f, 0.40f, 1.00f); // Darker gray on hover
    colors[ImGuiCol_TabActive] = ImVec4(0.40f, 0.40f, 0.40f, 1.00f);
    colors[ImGuiCol_TabUnfocused] = ImVec4(0.18f, 0.18f, 0.18f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.40f, 0.40f, 0.40f, 1.00f);
    colors[ImGuiCol_TableHeaderBg] = ImVec4(0.19f, 0.19f, 0.20f, 1.00f);
    colors[ImGuiCol_TableBorderStrong] = ImVec4(0.31f, 0.31f, 0.35f, 1.00f);
    colors[ImGuiCol_TableBorderLight] = ImVec4(0.23f, 0.23f, 0.25f, 1.00f);
    colors[ImGuiCol_DockingPreview] = ImVec4(0.45f, 0.45f, 0.45f, 1.00f); // Docking preview in gray
    colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.18f, 0.18f, 0.18f, 1.00f); // Empty dock background
  } else if (theme == SDL_SYSTEM_THEME_LIGHT) {
    // Setting the colors (Light version)
    colors[ImGuiCol_Text] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.95f, 0.95f, 0.95f, 1.00f); // Light background
    colors[ImGuiCol_ChildBg] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.98f, 0.98f, 0.98f, 1.00f);
    colors[ImGuiCol_Border] = ImVec4(0.70f, 0.70f, 0.70f, 1.00f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.85f, 0.85f, 0.85f, 1.00f); // Light frame background
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.80f, 0.80f, 0.80f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.85f, 0.85f, 0.85f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.95f, 0.95f, 0.95f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.80f, 0.80f, 0.80f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.70f, 0.70f, 0.70f, 1.00f);

    // Accent colors with a soft pastel gray-green
    colors[ImGuiCol_CheckMark] = ImVec4(0.55f, 0.65f, 0.55f, 1.00f); // Soft gray-green for check marks
    colors[ImGuiCol_SliderGrab] = ImVec4(0.55f, 0.65f, 0.55f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.60f, 0.70f, 0.60f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.85f, 0.85f, 0.85f, 1.00f); // Light button background
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.80f, 0.80f, 0.80f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.70f, 0.70f, 0.70f, 1.00f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.65f, 0.65f, 0.65f, 1.00f);
    colors[ImGuiCol_Separator] = ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
    colors[ImGuiCol_SeparatorHovered] = ImVec4(0.65f, 0.65f, 0.65f, 1.00f);
    colors[ImGuiCol_SeparatorActive] = ImVec4(0.70f, 0.70f, 0.70f, 1.00f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.55f, 0.65f, 0.55f, 1.00f); // Accent color for resize grips
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.60f, 0.70f, 0.60f, 1.00f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.65f, 0.75f, 0.65f, 1.00f);
    colors[ImGuiCol_Tab] = ImVec4(0.85f, 0.85f, 0.85f, 1.00f); // Tabs background
    colors[ImGuiCol_TabHovered] = ImVec4(0.80f, 0.80f, 0.80f, 1.00f);
    colors[ImGuiCol_TabActive] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
    colors[ImGuiCol_TabUnfocused] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.75f, 0.75f, 0.75f, 1.00f);
    colors[ImGuiCol_DockingPreview] = ImVec4(0.55f, 0.65f, 0.55f, 1.00f); // Docking preview in gray-green
    colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
  } else {
    colors[ImGuiCol_Text] = ImVec4(0.95f, 0.96f, 0.98f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.36f, 0.42f, 0.47f, 1.00f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.11f, 0.15f, 0.17f, 1.00f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.15f, 0.18f, 0.22f, 1.00f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.08f, 0.08f, 0.08f, 0.94f);
    colors[ImGuiCol_Border] = ImVec4(0.08f, 0.10f, 0.12f, 1.00f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.20f, 0.25f, 0.29f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.12f, 0.20f, 0.28f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.09f, 0.12f, 0.14f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.09f, 0.12f, 0.14f, 0.65f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.08f, 0.10f, 0.12f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.00f, 0.00f, 0.00f, 0.51f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.15f, 0.18f, 0.22f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.02f, 0.02f, 0.02f, 0.39f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.20f, 0.25f, 0.29f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.18f, 0.22f, 0.25f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.09f, 0.21f, 0.31f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.28f, 0.56f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.28f, 0.56f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.37f, 0.61f, 1.00f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.20f, 0.25f, 0.29f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.28f, 0.56f, 1.00f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.06f, 0.53f, 0.98f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.19f, 0.30f, 0.38f, 0.97f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    colors[ImGuiCol_Separator] = ImVec4(0.20f, 0.25f, 0.29f, 1.00f);
    colors[ImGuiCol_SeparatorHovered] = ImVec4(0.10f, 0.40f, 0.75f, 0.78f);
    colors[ImGuiCol_SeparatorActive] = ImVec4(0.10f, 0.40f, 0.75f, 1.00f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.26f, 0.59f, 0.98f, 0.25f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.67f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.26f, 0.59f, 0.98f, 0.95f);
    colors[ImGuiCol_Tab] = ImVec4(0.11f, 0.15f, 0.17f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
    colors[ImGuiCol_TabActive] = ImVec4(0.20f, 0.25f, 0.29f, 1.00f);
    colors[ImGuiCol_TabUnfocused] = ImVec4(0.11f, 0.15f, 0.17f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.11f, 0.15f, 0.17f, 1.00f);
    colors[ImGuiCol_DockingPreview] = ImVec4(0.26f, 0.59f, 0.98f, 0.70f);
    colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_PlotLines] = ImVec4(0.61f, 0.61f, 0.61f, 1.00f);
    colors[ImGuiCol_PlotLinesHovered] = ImVec4(1.00f, 0.43f, 0.35f, 1.00f);
    colors[ImGuiCol_PlotHistogram] = ImVec4(0.06f, 0.53f, 0.98f, 1.00f);
    colors[ImGuiCol_PlotHistogramHovered] = ImVec4(0.28f, 0.56f, 1.00f, 1.00f);
    colors[ImGuiCol_TableHeaderBg] = ImVec4(0.19f, 0.19f, 0.20f, 1.00f);
    colors[ImGuiCol_TableBorderStrong] = ImVec4(0.31f, 0.31f, 0.35f, 1.00f);
    colors[ImGuiCol_TableBorderLight] = ImVec4(0.23f, 0.23f, 0.25f, 1.00f);
    colors[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.06f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.26f, 0.59f, 0.98f, 0.35f);
    colors[ImGuiCol_DragDropTarget] = ImVec4(1.00f, 1.00f, 0.00f, 0.90f);
    colors[ImGuiCol_NavHighlight] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
    colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.35f);
  }
}

void Application::updateFonts() {
  ImGuiIO& io{ImGui::GetIO()};
  // ImGUI font
  const float scale = std::max(SDL_GetWindowPixelDensity(m_window->getNativeWindow()), SDL_GetWindowDisplayScale(m_window->getNativeWindow()));
  const auto fontSize = 12.f * SettingsManager::instance().getValue("uiScale", 1.f);
  const std::string font_path{Resources::font_path("MPLUSRounded1c-Medium.ttf").generic_string()};
  const std::string font_path_sinhala{Resources::font_path("NotoSansSinhala-Medium.ttf").generic_string()};
  const std::string font_path_jetbrains{Resources::font_path("JetBrainsMono-Medium.ttf").generic_string()};
  const std::string font_path_awesome{Resources::font_path("Font Awesome 6 Free-Solid-900.otf").generic_string()};
  const std::string font_path_mono{Resources::font_path("mplus-1m-regular.ttf").generic_string()};

  static constexpr ImWchar specialChar[] = {
      /* clang-format off */
      0x0001, 0xFFFF,
      0
      /* clang-format on */
  };

  ImVector<ImWchar> ranges;
  ImFontGlyphRangesBuilder builder;
  builder.AddRanges(specialChar);
  builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
  builder.AddRanges(io.Fonts->GetGlyphRangesJapanese());
  builder.BuildRanges(&ranges);
  ImFontConfig config;
  config.RasterizerDensity = scale;
  io.Fonts->Clear();
  config.MergeMode = false;
  m_mainFont = io.FontDefault = io.Fonts->AddFontFromFileTTF(font_path.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->Build();
  config.MergeMode = true;
  io.Fonts->AddFontFromFileTTF(font_path_sinhala.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->AddFontFromFileTTF(font_path_jetbrains.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->AddFontFromFileTTF(font_path_awesome.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->Build();

  config = ImFontConfig();
  config.FontLoaderFlags = ImGuiFreeTypeBuilderFlags_Bold;
  config.MergeMode = false;
  m_monoFont = io.Fonts->AddFontFromFileTTF(font_path_mono.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->Build();
  config.MergeMode = true;
  io.Fonts->AddFontFromFileTTF(font_path_sinhala.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->AddFontFromFileTTF(font_path_jetbrains.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->AddFontFromFileTTF(font_path_awesome.c_str(), fontSize, &config, ranges.Data);
  io.Fonts->Build();
}

void Application::serializeSettings() {
  size_t len = 0;
  const char* state = ImGui::SaveIniSettingsToMemory(&len);
  if (!Database::instance() || Database::instance()->basePath.empty()) {

    SettingsManager::instance().setValue("imguiState", std::string{state, len});
  } else {
    TransientSettingsManager::instance().setValue("imguiState", std::string{state, len});
    Database::instance()->serializeSettings();
  }
  (void)SettingsManager::instance().save(m_userConfigPath / kSettingsFilename.data());
}

void Application::initializeImGuiBackends() {
  ImGui_ImplSDL3_InitForSDLGPU(m_window->getNativeWindow());
  ImGui_ImplSDLGPU3_InitInfo info;
  info.Device = m_renderer->device();
  info.ColorTargetFormat = m_window->swapchainFormat();
  ImGui_ImplSDLGPU3_Init(&info);
}

void Application::runPausedFrames(const std::function<bool()>& running, const std::function<void()>& draw, const std::function<void()>& quit) {
  ImGuiContext* editorContext = ImGui::GetCurrentContext();
  if (!m_pausedContext) {
    // The editor's fonts, shared rather than built again; no saved settings, and no viewports of its own
    m_pausedContext = ImGui::CreateContext(ImGui::GetIO().Fonts);
    ImGui::SetCurrentContext(m_pausedContext);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    initializeImGuiBackends();
    m_themeManager.applyMainTheme(SettingsManager::instance().getValue("uiScale", 1.f));
  }
  ImGui::SetCurrentContext(m_pausedContext);

  while (running()) {
    SDL_Event event{};
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL3_ProcessEvent(&event);
      if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        quit();
        stop();
      }
    }
    if (SDL_GetWindowFlags(m_window->getNativeWindow()) & SDL_WINDOW_MINIMIZED) {
      SDL_Delay(10);
      continue;
    }
    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    draw();
    ImGui::Render();
    renderFrame(Color(0, 0, 0), ImGui::GetDrawData());
    m_renderer->endFrame();
  }

  ImGui::SetCurrentContext(editorContext);
  ImGui::GetIO().ClearEventsQueue();
  ImGui::GetIO().ClearInputMouse();
  ImGui::GetIO().ClearInputKeys();
  ImGui::ClearActiveID();
}

void Application::renderFrame(const Color& clearColor, ImDrawData* drawData) {
  SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(m_renderer->device());
  SDL_GPUTexture* swapchainTexture = nullptr;
  Uint32 width = 0;
  Uint32 height = 0;
  if (!SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, m_window->getNativeWindow(), &swapchainTexture, &width, &height)) {
    APP_ERROR("Failed to acquire swapchain texture: {}", SDL_GetError());
  }

  // The swapchain texture is null while the window is minimized
  if (swapchainTexture) {
    if (drawData) {
      // The window may have been resized since the frame started, render to the swapchain at the size it actually is
      if (drawData->DisplaySize.x > 0.f && drawData->DisplaySize.y > 0.f) {
        drawData->FramebufferScale = ImVec2(width / drawData->DisplaySize.x, height / drawData->DisplaySize.y);
      }
      ImGui_ImplSDLGPU3_PrepareDrawData(drawData, commandBuffer);
    }

    const Color::Rgb rgb = clearColor.rgba();
    SDL_GPUColorTargetInfo colorTarget{};
    colorTarget.texture = swapchainTexture;
    colorTarget.clear_color = {Color::red(rgb) / 255.f, Color::green(rgb) / 255.f, Color::blue(rgb) / 255.f, 1.f};
    colorTarget.load_op = SDL_GPU_LOADOP_CLEAR;
    colorTarget.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer, &colorTarget, 1, nullptr);
    if (drawData) {
      ImGui_ImplSDLGPU3_RenderDrawData(drawData, commandBuffer, renderPass);
    }
    SDL_EndGPURenderPass(renderPass);
  }
  SDL_SubmitGPUCommandBuffer(commandBuffer);
}

ExitStatus Application::run() {
  /* Do an initial clear */
  renderFrame(Color(28, 38, 43), nullptr);

  if (m_exitStatus == ExitStatus::Failure) {
    return m_exitStatus;
  }

  // Setup Dear ImGui context
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  /* Allocate a much larger temp buffer for large strings */
  // ImGui::GetCurrentContext()->TempBuffer.resize(8192 * 3 + 2);
  ImPlot::CreateContext();
  ImGui::DockLayout::registerSettingsHandler();
  ImGui::ToolBarManager::registerSettingsHandler();
  ImGuiIO& io{ImGui::GetIO()};

  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_ViewportsEnable | ImGuiConfigFlags_NavEnableGamepad;
  // io.ConfigWindowsMoveFromTitleBarOnly = true;
  io.ConfigInputTrickleEventQueue = false;
  // io.ConfigDockingWithShift = true;
  io.ConfigDpiScaleFonts = true;
  io.ConfigDpiScaleViewports = true;
  io.IniFilename = nullptr;

  //  Setup Platform/Renderer backends
  initializeImGuiBackends();

  const auto imguiState = SettingsManager::instance().getValue<std::string>("imguiState", "");
  if (!imguiState.empty()) {
    ImGui::LoadIniSettingsFromMemory(imguiState.c_str(), imguiState.length());
  }
  updateFonts();

  m_running = true;
  m_requestScaleUpdate = true;

  m_mainWindow = std::make_unique<MainWindow>();
  m_themeManager.initialize(std::filesystem::path(m_userConfigPath) / "themes", SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK);
  m_themeManager.serializeAllThemes();
  m_themeManager.applyMainTheme(SettingsManager::instance().getValue("uiScale", 1.f));
  const auto lastProject = SettingsManager::instance().getValue<std::string>("lastProject", "");
  bool needsInitialProjectLoad = !lastProject.empty() && std::filesystem::is_regular_file(lastProject) &&
                                 (std::filesystem::path(lastProject).extension() == ".rpgproject" || std::filesystem::path(lastProject).extension() == ".rmmzproject");
  // Check if we need to run the FirstBoot wizard
  if (!SettingsManager::instance().getValue("ranFirstBootWizard", false)) {
    m_firstBootWizard = std::make_unique<FirstBootWizard>();
    m_firstBootWizard->addPage(std::make_shared<ExperimentalWarning>());
    m_firstBootWizard->addPage(std::make_shared<WelcomePage>());
#if 0
    m_firstBootWizard->addPage(std::make_shared<UISettingsPage>());
#endif
    m_firstBootWizard->addPage(std::make_shared<RPGMakerLocationAndVersionPage>());
    m_firstBootWizard->addPage(std::make_shared<ProjectLocationPage>());
  }

  SDL_ShowWindow(m_window->getNativeWindow());
  SDL_RaiseWindow(m_window->getNativeWindow());
  SDL_FlashWindow(m_window->getNativeWindow(), SDL_FLASH_UNTIL_FOCUSED);

  float frameTime = 0.f;
  float saveTime = 0.f;
  while (m_running) {
    // We need to call this every frame until we get the version listings
    if (!NWJSVersionManager::instance().isFullyInitialized()) {
      NWJSVersionManager::instance().initialize();
    }

    if (m_requestScaleUpdate) {
      updateFonts();
      m_themeManager.applyMainTheme(SettingsManager::instance().getValue("uiScale", 1.f));
      m_requestScaleUpdate = false;
    }
    DownloadManager::instance().processDownloads();
    ArchiveManager::instance().processJobs();

    SDL_Event event{};
    SDL_PumpEvents();
    while (SDL_PollEvent(&event) == 1) {
      ImGui_ImplSDL3_ProcessEvent(&event);

      if (event.type == SDL_EVENT_QUIT) {
        stop();
      }

      if (event.type == SDL_EVENT_SYSTEM_THEME_CHANGED) {
        m_themeManager.setSystemDark(SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK);
        m_requestScaleUpdate = true;
      }

      if (event.type >= SDL_EVENT_WINDOW_SHOWN && event.type <= SDL_EVENT_WINDOW_HDR_STATE_CHANGED && event.window.windowID == SDL_GetWindowID(m_window->getNativeWindow())) {
        onEvent(event.window);
      }
    }

    if (m_mainWindow) {
      m_mainWindow->preRender();
    }

    // Start the Dear ImGui frame
    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();

    ImGui::NewFrame();
    // Plugins load and unload here, inside the frame, as onLoad and onUnload may use ImGui
    EditorPluginManager::instance().update();
    // ImGui::GetCurrentContext()->CurrentDpiScale = std::max(SDL_GetWindowPixelDensity(m_window->getNativeWindow()), SDL_GetWindowDisplayScale(m_window->getNativeWindow()));

    frameTime += ImGui::GetIO().DeltaTime;
    saveTime += ImGui::GetIO().DeltaTime;

    if (m_firstBootWizard && m_firstBootWizard->draw()) {
      SettingsManager::instance().setValue("ranFirstBootWizard", true);
      m_firstBootWizard.reset();
    }

    if (std::exchange(m_quitRequested, false)) {
      // Quitting closes the project first, so the user gets the chance to save and the save finishes before the loop ends
      if (m_mainWindow && !m_firstBootWizard) {
        m_mainWindow->requestClose([this] { m_running = false; });
      } else {
        m_running = false;
      }
    }

    if (!m_firstBootWizard) {
      if (m_mainWindow) {
        m_mainWindow->draw();
      }

      if (needsInitialProjectLoad && m_mainWindow) {
        m_mainWindow->load(lastProject, std::filesystem::path(lastProject).remove_filename().generic_string());
        needsInitialProjectLoad = false;
      }
    }

    // Rendering
    ImGui::Render();

    ImGui::UpdatePlatformWindows();

    if (m_mainWindow && m_mainWindow->databaseValid() && !m_mainWindow->transientSettingsLoaded()) {
      m_mainWindow->loadTransientSettings();
    }

    // Closing a project goes back to the layout used without one
    if (m_mainWindow && m_mainWindow->takeLayoutResetRequest()) {
      ImGui::ClearIniSettings();
      const auto state = SettingsManager::instance().getValue<std::string>("imguiState", {});
      if (!state.empty()) {
        ImGui::LoadIniSettingsFromMemory(state.c_str(), state.length());
      }
    }

    const ImVec4& windowBg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    renderFrame(Color(windowBg.x * 255, windowBg.y * 255, windowBg.z * 255), ImGui::GetDrawData());
    ImGui::RenderPlatformWindowsDefault();
    m_renderer->endFrame();

    // Process file queues at every 1000th of a second to prevent UI stalls
#ifndef DEBUG
    if (frameTime >= (1.f / 1000.f)) {
#else
    if (frameTime >= (1.f / 20.f)) {
#endif
      FileQueue::instance().proc();
      frameTime = 0.f;
    }

    if (io.WantSaveIniSettings && saveTime >= (1.f / 60.f)) {
      serializeSettings();
      saveTime = 0.f;
    }
  }

  EditorPluginManager::instance().shutdownAllPlugins();
  assert(!FileQueue::instance().hasTasks());
  FileQueue::instance().reset();
  return m_exitStatus;
}

void Application::stop() {
  // Handled in the frame, the close request needs ImGui
  m_quitRequested = true;
}

void Application::onEvent(const SDL_WindowEvent& event) {
  switch (event.type) {
  case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
    return onClose();
  case SDL_EVENT_WINDOW_MINIMIZED:
    return onMinimize();
  case SDL_EVENT_WINDOW_SHOWN:
    return onShown();
  case SDL_EVENT_WINDOW_RESIZED: {
    if (!(SDL_GetWindowFlags(m_window->getNativeWindow()) & SDL_WINDOW_MAXIMIZED)) {
      SettingsManager::instance().setValue("window/w", event.data1);
      SettingsManager::instance().setValue("window/h", event.data2);
    }
    SettingsManager::instance().setValue<bool>("window/maximized", SDL_GetWindowFlags(m_window->getNativeWindow()) & SDL_WINDOW_MAXIMIZED);
    break;
  }
  case SDL_EVENT_WINDOW_MOVED: {
    SettingsManager::instance().setValue("window/x", event.data1);
    SettingsManager::instance().setValue("window/y", event.data2);
    SettingsManager::instance().setValue<bool>("window/maximized", SDL_GetWindowFlags(m_window->getNativeWindow()) & SDL_WINDOW_MAXIMIZED);
    break;
  }
  case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
  case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
    m_requestScaleUpdate = true;
    break;
  }
  case SDL_EVENT_WINDOW_MAXIMIZED: {
    SettingsManager::instance().setValue<bool>("window/maximized", SDL_GetWindowFlags(m_window->getNativeWindow()) & SDL_WINDOW_MAXIMIZED);
    break;
  }
  default:
    // Do nothing otherwise
    return;
  }
}

void Application::onMinimize() { m_minimized = true; }

void Application::onShown() { m_minimized = false; }

void Application::onClose() { stop(); }

#include "misc/cpp/imgui_stdlib.h"

void Application::handleCrash(std::string trace) {
  // TODO: Create a dedicated class for this
  // Shutdown normal ImGui
  ImGui_ImplSDLGPU3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  // The renderer doesn't depend on the window, so a fresh window is all the crash screen needs
  m_window.reset();
  auto settings = SettingsManager::instance().getValue<Window::Settings>("window", {});
  settings.title = kApplicationTitle;
  m_window = std::make_unique<Window>(settings, *m_renderer);

  ImGui::CreateContext();

  ImGuiIO& io{ImGui::GetIO()};

  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_ViewportsEnable | ImGuiConfigFlags_NavEnableGamepad;
  // io.ConfigWindowsMoveFromTitleBarOnly = true;
  io.ConfigInputTrickleEventQueue = false;
  // io.ConfigDockingWithShift = true;
  io.ConfigDpiScaleFonts = true;
  io.ConfigDpiScaleViewports = true;
  io.IniFilename = nullptr;

  initializeImGuiBackends();
  m_themeManager.applyMainTheme(SettingsManager::instance().getValue<float>("uiScale", 1.f));
  updateFonts();

  SDL_ShowWindow(m_window->getNativeWindow());
  SDL_RaiseWindow(m_window->getNativeWindow());
  SDL_FlashWindow(m_window->getNativeWindow(), SDL_FLASH_UNTIL_FOCUSED);

  bool should_exit = false;
  while (!should_exit) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL3_ProcessEvent(&event);
      if (event.type == SDL_EVENT_QUIT) {
        should_exit = true;
      }
    }

    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(10, 10));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize - ImVec2(20, 20));
    ImGui::Begin(trNOOP("Crash Report"), nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);

    ImGui::TextUnformatted(trNOOP("Oh no! The application has crashed."));
    ImGui::TextWrapped("%s", trNOOP("The following report has been generated:"));
    ImGui::Separator();
    ImGui::InputTextMultiline("##trace", &trace,
                              ImVec2{-1, ImGui::GetContentRegionAvail().y - (ImGui::CalcItemSize(ImGui::CalcTextSize(trNOOP("Close")), 0, 0).y + ImGui::GetStyle().FramePadding.y * 4)},
                              ImGuiInputTextFlags_ReadOnly);
    if (ImGui::Button(trNOOP("Close"))) {
      should_exit = true;
    }
    ImGui::End();

    ImGui::Render();
    ImGui::UpdatePlatformWindows();
    renderFrame(Color(0, 0, 0), ImGui::GetDrawData());
    ImGui::RenderPlatformWindowsDefault();
    m_renderer->endFrame();
  }
}

} // namespace App
