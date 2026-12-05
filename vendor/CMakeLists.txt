include(FetchContent)

# Dependencies

FetchContent_Declare(
        fmt
        GIT_REPOSITORY "https://github.com/fmtlib/fmt.git"
        GIT_TAG 10.2.1)

FetchContent_Declare(
        imgui
        #GIT_REPOSITORY "https://github.com/ocornut/imgui.git"
        GIT_REPOSITORY "https://github.com/Antidote/imgui"
        #GIT_TAG docking # Branch: docking
        GIT_TAG docking-layout
)

#FetchContent_Declare(
#        ImGuiFileDialog
#        GIT_REPOSITORY "https://github.com/aiekick/ImGuiFileDialog.git"
#        GIT_TAG v0.6.7
#)

FetchContent_Declare(
        clip
        GIT_REPOSITORY "https://github.com/dacap/clip.git"
        GIT_TAG main
)

FetchContent_Declare(
        implot
        GIT_REPOSITORY "https://github.com/epezent/implot.git"
        GIT_TAG master
)

FetchContent_Declare(
        imguicolortextedit
        GIT_REPOSITORY "https://github.com/goossens/ImGuiColorTextEdit.git"
        GIT_TAG a74fb090d2ea9276ae6c35c2f6ab39491c7d404f
)

FetchContent_Declare(
        SDL3
        GIT_REPOSITORY "https://github.com/libsdl-org/SDL.git"
        #GIT_TAG release-3.2.24
        GIT_TAG main
)

FetchContent_Declare(
        SDL3_image
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_image
        GIT_TAG release-3.2.4
)

FetchContent_Declare(
        SPIRV-Cross
        GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
        GIT_TAG vulkan-sdk-1.4.363.0
)

FetchContent_Declare(
        SDL3_shadercross
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_shadercross
        GIT_TAG main
        # We provide SPIRV-Cross ourselves and don't use DXC
        GIT_SUBMODULES ""
)

#FetchContent_Declare(
#        SDL3_mixer
#        GIT_REPOSITORY https://github.com/libsdl-org/SDL_mixer
#        GIT_TAG main
#)

FetchContent_Declare(
        spdlog
        GIT_REPOSITORY "https://github.com/gabime/spdlog.git"
        GIT_TAG v1.17.0)

FetchContent_Declare(json
        GIT_REPOSITORY "https://github.com/nlohmann/json.git"
)

FetchContent_Declare(magic_enum
        GIT_REPOSITORY "https://github.com/Neargye/magic_enum.git"
)

FetchContent_Declare(
        SFML
        GIT_REPOSITORY https://github.com/SFML/SFML.git
        GIT_TAG 2.6.2)
FetchContent_MakeAvailable(
        SFML
)

if (NOT TARGET freetype)
    FetchContent_Declare(freetype2
            GIT_REPOSITORY "https://github.com/freetype/freetype"
            GIT_TAG VER-2-14-1
    )
    FetchContent_MakeAvailable(
            freetype2
    )
endif ()

FetchContent_Declare(curl
        GIT_REPOSITORY "https://github.com/curl/curl.git"
        GIT_TAG curl-8_16_0
)

FetchContent_Declare(cpuid
        GIT_REPOSITORY "https://github.com/anrieff/libcpuid.git"
        GIT_TAG v0.7.0
)

FetchContent_Declare(athena
        GIT_REPOSITORY "https://github.com/libAthena/athena.git"
        GIT_TAG master
)

FetchContent_Declare(liblcf
        GIT_REPOSITORY "https://github.com/EasyRPG/liblcf.git"
)

FetchContent_Declare(moloader
        GIT_REPOSITORY "https://github.com/Antidote/moloader.git"
        GIT_TAG main
)

FetchContent_Declare(
        cpptrace
        GIT_REPOSITORY https://github.com/jeremy-rifkin/cpptrace.git
        GIT_TAG v1.0.4 # <HASH or TAG>
)

FetchContent_Declare(
        libarchive
        GIT_REPOSITORY https://github.com/libarchive/libarchive.git
        GIT_TAG v3.8.2
)

FetchContent_Declare(
        treesitter
        GIT_REPOSITORY "https://github.com/tree-sitter/tree-sitter.git"
        GIT_TAG v0.25.2
        SOURCE_SUBDIR  "lib" # Tells CMake to look directly inside /lib for CMakeLists.txt
)

FetchContent_Declare(
        treesitter_javascript
        GIT_REPOSITORY "https://github.com/tree-sitter/tree-sitter-javascript.git"
        GIT_TAG v0.25.0
        SOURCE_SUBDIR "DISABLE_INTERNAL_BUILD" # Prevents CMake from loading its own CMakeLists.txt
)

# Settings

# For SDL2 to be able to override options
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

set(BUILD_STATIC_LIBRARIES ON)
set(BUILD_SHARED_LIBRARIES OFF)
set(BUILD_CURL_EXE OFF)
set(CURL_USE_LIBPSL OFF)
set(DOCTEST_NO_INSTALL ON)
set(FMT_INSTALL OFF)
set(FMT_STATIC ON)
set(SDL3_DISABLE_SDL2MAIN ON)
set(SDL_STATIC_ENABLED_BY_DEFAULT OFF)
set(BUILD_SHARED_LIBS OFF)
set(SPDLOG_USE_STD_FORMAT ON)
set(SPDLOG_BUILD_SHARED OFF)
set(SPDLOG_ENABLE_PCH ON)
set(SDLIMAGE_VENDORED OFF)
set(SDLSHADERCROSS_VENDORED OFF)
set(SDLSHADERCROSS_DXC OFF)
set(SDLSHADERCROSS_SHARED OFF)
set(SDLSHADERCROSS_STATIC ON)
set(SDLSHADERCROSS_SPIRVCROSS_SHARED OFF)
set(SDLSHADERCROSS_CLI OFF)
set(SDLSHADERCROSS_INSTALL OFF)
set(SPIRV_CROSS_CLI OFF)
set(SPIRV_CROSS_ENABLE_TESTS OFF)
set(SPIRV_CROSS_SKIP_INSTALL ON)
set(SPIRV_CROSS_SHARED OFF)
set(SPIRV_CROSS_STATIC ON)
set(LIBLCF_WITH_XML OFF)
set(JSON_ImplicitConversions OFF)
set(LIBLCF_WITH_INI OFF)
if (APPLE)
    set(LIBLCF_WITH_ICU OFF)
endif ()
# Populate

FetchContent_MakeAvailable(SPIRV-Cross)
# SDL_shadercross only looks for an installed SPIRV-Cross when this target doesn't exist
add_library(spirv_cross_c ALIAS spirv-cross-c)
# SDL_shadercross exports its targets to the build tree, which needs its dependencies exported too
export(TARGETS spirv-cross-c spirv-cross-core spirv-cross-glsl spirv-cross-hlsl spirv-cross-msl spirv-cross-cpp spirv-cross-reflect
       NAMESPACE "spirv-cross::" FILE "${CMAKE_BINARY_DIR}/spirv-cross-targets.cmake")

FetchContent_MakeAvailable(
        SDL3
        SDL3_image
        SDL3_shadercross
        spdlog
        json
        magic_enum
        clip
        curl
        liblcf
        imgui
        imguicolortextedit
        implot
        cpuid
        athena
        moloader
        cpptrace
        libarchive
        treesitter
        treesitter_javascript
)

# SDL_shadercross returns false from functions returning pointers, which isn't valid in C23
set_target_properties(SDL3_shadercross-static PROPERTIES C_STANDARD 17)

add_library(tree-sitter-javascript STATIC
        ${treesitter_javascript_SOURCE_DIR}/src/parser.c
        ${treesitter_javascript_SOURCE_DIR}/src/scanner.c
)

target_include_directories(tree-sitter-javascript
        PUBLIC
        ${treesitter_javascript_SOURCE_DIR}/src
        ${treesitter_SOURCE_DIR}/lib/include
)

target_link_libraries(tree-sitter-javascript PRIVATE tree-sitter)

message(${CMAKE_CXX_COMPILER_ID})

if (CMAKE_CXX_COMPILER_ID STREQUAL "GCC")
    target_compile_options(archive_static PRIVATE -Wno-error)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_ID STREQUAL "CLANG")
    target_compile_options(archive_static PRIVATE -Wno-error)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(archive_static PRIVATE /WX-)
endif ()
add_subdirectory(imgui-setup)
add_subdirectory(imgui-texteditor-setup)

#target_include_directories(ImGuiFileDialog PRIVATE ${imgui_SOURCE_DIR})
#target_compile_definitions(ImGuiFileDialog PRIVATE USE_THUMBNAILS DONT_DEFINE_AGAIN__STB_IMAGE_IMPLEMENTATION)
#target_compile_options(ImGuiFileDialog PRIVATE "-Wno-deprecated-enum-enum-conversion")