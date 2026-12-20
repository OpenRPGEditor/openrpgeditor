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

For MZ effects, CMake looks for an installed Effekseer runtime, then uses
the checkout in `vendor/Effekseer` or fetches the pinned version. To prepare
an offline build, run `git submodule update --init vendor/Effekseer` while
connected. Pass `-DORE_WITH_EFFEKSEER=OFF` to skip the runtime.
