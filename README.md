# OpenRPGEditor on GlacierUI

CMake looks for GlacierUI, spdlog and SDL3_mixer and reports any it needs to build from pinned sources. For an offline build, unpack those checkouts into `vendor/glacierui`, `vendor/spdlog` and `vendor/mixer` along with GlacierUI’s own dependencies.

The event script preview uses [QuickJS-NG v0.18.0](https://github.com/quickjs-ng/quickjs/releases/tag/v0.18.0).
For offline builds, put its sources in `vendor/quickjs` or set
`FETCHCONTENT_SOURCE_DIR_QUICKJS` to a local checkout.

From the OpenRPGEditor root run

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
build/OpenRPGEditor /path/to/Game.rpgproject
```

You can also pass a Game.rmmzproject file or the project directory.
Set `GLACIER_SOURCE_DIR` to use another checkout.

Select a map, move an event or paint regions. Save writes the active map.
In the Database tab, Save writes Tilesets.json. Reload discards changes to
the active document. Use a copy of your project while the port is underway.

For MZ effects, CMake looks for an installed Effekseer runtime, then uses
the checkout in `vendor/Effekseer` or fetches the pinned version. To prepare
an offline build, run `git submodule update --init vendor/Effekseer` while
connected. Pass `-DORE_WITH_EFFEKSEER=OFF` to skip the runtime.

Run `OpenRPGEditor --animation=1 "/path/to/project"` for an animation preview.
The full MZ renderer uses OpenGL where available. Add `--effect-sprites`
to draw unlit sprites, rings, ribbons, tracks and file-based models through
Glacier, or `--vk` to use Glacier’s Vulkan backend. Both paths support PNG
textures with normal, additive, subtractive, multiply and opaque blending.
Textures can repeat, mirror or clamp across particle and model surfaces.
Leave both flags off for advanced materials, procedural models and effects
that require depth writes. Neither preview
captures a game background, so Effekseer’s background distortion pass is
inactive. Other particles in the same effect still render. Use
`--animation-frame=5 --snapshot frame.ppm` to capture a specific tick.
Set `ORE_MZ_TEST_PROJECT` to an unmodified MZ starter project to run the
optional frame and missing-resource tests.

## Plugin forms

Link `OpenRPGEditor::PluginUi` and embed an `ore::script::PluginUi` widget.
Call `loadLayout(json)` for a data-only form or `loadScript(source)` for
AngelScript. The host can register more functions through the optional
`Bindings` callback. Forward input to `handleEvent` and render the widget
like any other GlacierUI control.

```angelscript
void buildUi() {
    ui::load("""["Map name",{"type":"LineEdit","id":"map"},{"type":"PushButton","text":"Clear","action":"clear"}]""");
}

void onUiEvent(const string &in id, const string &in action, const string &in value) {
    if (action == "clear")
        ui::setValue("map", "");
}
```

For a form that depends on runtime data, build it in `buildUi()` with
`ui::label`, `ui::lineEdit`, `ui::checkBox` and `ui::button`. Group controls
with `ui::beginRow()` and `ui::endRow()`. Both paths use the same event
callback. Call `setEditing(true)` to open the embedded designer. Passing
`false` applies a valid layout and leaves an invalid draft open for repair.

Open a plugin with `--plugin path/to/main.as` or pass `--layout form.json`
for a standalone form. Combine them to give a script a separate layout.
Choose **Tools → Layout Designer** to build a dialog in its own window.
Use `--layout-designer` to start with a blank form or add `--layout form.json`
to edit an existing file. The designer follows the editor's scale and theme.
In developer builds, **Tools → Edit Running Form** starts from a live form.
Changes appear in the running editor. Save explicitly to write a file.

With `--plugin`, add `--design` to start in the embedded plugin designer.
The Plugins menu switches between editing and preview, and saves edits to
the provided layout file.
Scripts can query `editor::mapName()`, `editor::width()` and `editor::height()`.
The Debug menu opens tile data and plugin diagnostics in separate windows.

## Interactive web deployment

Run `OpenRPGEditor --interactive` in a terminal or pipe commands into it.
For example, save the following lines as `deploy.txt` and run
`OpenRPGEditor --interactive < deploy.txt` from the directory containing My Game.

```text
project "My Game/Game.rpgproject"
entry browser.js
export-web "Browser build"
entry
export-web "Original entry build"
status
quit
```

Each export needs a new directory outside the project. Paths are relative to
the process working directory. A bare `entry` restores the project's startup
script. Selecting a project clears the override, and a failed selection
clears the project so the next command cannot export the wrong game.
You can also start with `--interactive --web-entry browser.js PROJECT`.

Each command produces one flushed JSON line on stdout with `command`, `ok`
and an optional `error`. Use `help` for the command list. Blank lines and
lines starting with `#` are ignored. Commands run in order and continue after
errors. At EOF or `quit`, the process exits unsuccessfully if any command failed.
