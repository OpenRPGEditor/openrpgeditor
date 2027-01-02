#pragma once
#include "Editor/Map/MapZoom.hpp"
#include "glacier/core/CommandLineParser.hpp"
#include "glacier/core/Translation.hpp"
#include <array>
#include <limits>

namespace editor {
struct EditorCommandLine {
  glacier::CommandLineParser args{
      "OpenRPGEditor [options] [project folder | Game.rpgproject | Game.rmmzproject]\nUse -- before a path beginning with a dash. With no project, reopen the last workspace."};
  int category = -1;
  int packagePage = -1;
  int itemId = 0;
  int windowWidth = 1440;
  int windowHeight = 900;
  int zoomPercent{};
  int animation = 0;
  int animationFrame = 5;
  int setupPage = 0;
  std::string error;
  static constexpr std::array<std::string_view, 20> DATABASE_MODES{"--actors", "--classes",   "--skills",     "--items",        "--weapons",       "--armors", "--enemies",
                                                                   "--troops", "--states",    "--animations", "--tileset-view", "--common-events", "--system", "--types",
                                                                   "--terms",  "--constants", "--templates",  "--mappings",     "--documentation", "--locale"};
  static constexpr std::array PACKAGE_MODES{"--package", "--package-window", "--package-runtime", "--package-json"};

  EditorCommandLine() {
    args.add({"--snapshot", "Save one frame as PPM and exit", "FILE"});
    args.add({.name = "--interactive", .description = glacier::tr("Read deployment commands from standard input"), .group = "run"});
    args.add({.name = "--export-web", .description = glacier::tr("Export a browser game into a new directory"), .parameter = "DIR", .group = "run"});
    args.add({.name = "--web-entry", .description = glacier::tr("Replace js/main.js in the web export only"), .parameter = "FILE"});
    args.add({.name = "--width", .description = glacier::tr("Initial editor window width"), .parameter = "PX"});
    args.add({.name = "--height", .description = glacier::tr("Initial editor window height"), .parameter = "PX"});
    args.add({.name = "--zoom", .description = glacier::tr("Set the starting map zoom in 25% steps (25 to 400)"), .parameter = "PERCENT"});
    args.add({"--profile", "Benchmark rendering without VSync", "", false, "run"});
    args.add({"--smoke", "Load a project and run startup checks", "", false, "run"});
    args.add({"--gl", "Use OpenGL", "", false, "renderer"});
    args.add({"--vk", "Use Vulkan", "", false, "renderer"});
    args.add({"--project-fonts", "Use the current project’s fonts for missing characters"});
    args.add({"--plugin", "Run an editor plugin", "FILE"});
    args.add({"--layout", "Load a UI layout", "FILE"});
    args.add({"--design", "Design a form or edit the supplied plugin layout"});
    args.add({"--layout-designer", "Open a separate designer window, optionally with --layout FILE"});
    args.add({"--plugin-editor", "Open the plugin editor"});
    args.add({"--game-debug", "Open the game debugger"});
    args.add({"--debug-windows", "Open the debug tools"});
    args.add({"--game-preview", "Show the map in game preview mode"});
    args.add({.name = "--developer-mode", .description = "Show developer controls for this launch"});
    args.add({.name = "--allow-missing-engines", .description = "Allow setup and blank projects without an RPG Maker installation for this launch"});
    args.add({"--first-boot", "Run the setup wizard, starting at page 1 by default", "[=1..6]", false, "view", "1"});
    args.add({"--animation", "Preview an animation by database ID", "ID", false, "view"});
    args.add({"--effect-sprites", "Preview unlit MZ sprites with Glacier instead of the full OpenGL effect renderer"});
    args.add({"--animation-frame", "Capture frame 0 to 3600 (default 5)", "N"});
    args.add({"--item", "Select the item with this ID in Items", "ID"});
    const auto view = [this](std::string_view name, std::string description) {
      args.add({std::string(name), std::move(description), "", false, "view"});
    };

    view("--nwjs-manager", glacier::tr("Open the NWJS Version Manager"));
    view("--downloads", glacier::tr("Open NW.js Downloads"));
    view("--about", "Show the About dialog");
    view("--settings", "Open interface settings");
    view("--fonts", "Open font settings");
    view("--new-project", "Show the New Project dialog");
    view("--file-dialog", "Show the built-in project picker");
    view("--regions", "Edit map regions");
    view("--directions", "Edit tileset passage directions");
    view("--event", "Open the event editor");
    for (const auto mode : DATABASE_MODES) {
      view(mode, "Open the " + std::string(mode.substr(2)) + " database page");
    }

    for (const auto mode : PACKAGE_MODES) {
      view(mode, "Open the " + std::string(mode + 2) + " settings page");
    }
  }

  bool parse(int argc, const char* const* argv) {
    if (!args.parse(argc, argv)) {
      return fail(args.error());
    }

    if (args.has("--help")) {
      return true;
    }

    if (!args.integer("--width", windowWidth, 640, 8192) || !args.integer("--height", windowHeight, 480, 8192) ||
        !args.integer("--zoom", zoomPercent, MapZoom::MINIMUM * MapZoom::PERCENT_PER_STEP, MapZoom::MAXIMUM * MapZoom::PERCENT_PER_STEP)) {
      return fail(args.error());
    }

    if (zoomPercent % MapZoom::PERCENT_PER_STEP != 0) {
      return fail(glacier::trFormat("Map zoom must be a multiple of {}", MapZoom::PERCENT_PER_STEP));
    }

    constexpr int last = std::numeric_limits<int>::max();
    if (!args.integer("--item", itemId, 1, last) || !args.integer("--animation", animation, 1, last) || !args.integer("--animation-frame", animationFrame, 0, 3600) ||
        !args.integer("--first-boot", setupPage, 1, 6)) {
      return fail(args.error());
    }

    for (size_t i = 0; i < DATABASE_MODES.size(); ++i) {
      if (args.has(DATABASE_MODES[i])) {
        category = int(i);
      }
    }

    for (size_t i = 0; i < PACKAGE_MODES.size(); ++i) {
      if (args.has(PACKAGE_MODES[i])) {
        packagePage = int(i);
      }
    }

    if (itemId) {
      if (!args.has("--items")) {
        const auto withItems = std::ranges::find(DATABASE_MODES, "--items");
        if (!args.selected("view").empty()) {
          return fail("--item requires the Items page");
        }

        category = int(withItems - DATABASE_MODES.begin());
      }
    }

    if (args.has("--effect-sprites") && !animation) {
      return fail("--effect-sprites requires --animation");
    }

    if (args.has("--animation-frame") && !animation) {
      return fail("--animation-frame requires --animation");
    }

    if (args.has("--interactive") && (args.has("--snapshot") || animation != 0)) {
      return fail(glacier::tr("Run deployment separately from snapshots and animation previews"));
    }

    if (args.has("--web-entry") && !args.has("--export-web") && !args.has("--interactive")) {
      return fail(glacier::tr("--web-entry requires --export-web or --interactive"));
    }

    if (args.has("--export-web") && (args.positional().empty() || args.has("--snapshot"))) {
      return fail(glacier::tr("Provide a project for --export-web and run --snapshot separately"));
    }

    if (args.positional().empty() && (args.has("--profile") || args.has("--smoke") || animation)) {
      return fail("Provide a project folder or game file for automated runs and animation previews");
    }

    if (args.has("--profile") && args.has("--snapshot")) {
      return fail("Use --profile or --snapshot separately");
    }

    return true;
  }

private:
  bool fail(std::string message) {
    error = std::move(message);
    return false;
  }
};
} // namespace editor
