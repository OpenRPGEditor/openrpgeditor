# OpenRPGEditor on GlacierUI

CMake looks for GlacierUI, spdlog and SDL3_mixer and reports any it needs to build from pinned sources. For an offline build, unpack those checkouts into `vendor/glacierui`, `vendor/spdlog` and `vendor/mixer` along with GlacierUI’s own dependencies. From the OpenRPGEditor root run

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

The MZ effects runtime lives in a Git submodule. Run
`git submodule update --init vendor/Effekseer` before configuring to build it.
Without the checkout, the editor still builds and CMake reports that effects
are unavailable. Use `-DORE_WITH_EFFEKSEER=OFF` to skip it explicitly.
