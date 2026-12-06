# Most sources include the same standard library and third-party headers, parsing those once per target instead of
# once per source is where most of the compile time went.
option(ORE_PRECOMPILED_HEADERS "Use precompiled headers" ON)

set(ORE_PCH_STD_HEADERS
        <algorithm>
        <array>
        <filesystem>
        <format>
        <functional>
        <map>
        <memory>
        <optional>
        <string>
        <string_view>
        <unordered_map>
        <vector>
)

set(ORE_PCH_DATABASE_HEADERS
        ${ORE_PCH_STD_HEADERS}
        <magic_enum/magic_enum.hpp>
        <nlohmann/json.hpp>
        <spdlog/spdlog.h>
)

set(ORE_PCH_EDITOR_HEADERS
        ${ORE_PCH_DATABASE_HEADERS}
        <imgui.h>
        <imgui_internal.h>
        <SDL3/SDL.h>
)

# ore_precompile_headers(<target> <headers>...)
function(ore_precompile_headers target)
    if (NOT ORE_PRECOMPILED_HEADERS)
        return()
    endif ()
    # CMake wraps these in #ifdef __cplusplus, C sources get an empty header
    target_precompile_headers(${target} PRIVATE ${ARGN})
endfunction()
