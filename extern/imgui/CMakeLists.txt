project(imgui LANGUAGES CXX)

add_library(imgui STATIC
        imconfig.h
        imgui.cpp imgui.h
        imgui_demo.cpp
        imgui_draw.cpp
        imgui_internal.h
        imgui_stacklayout.cpp imgui_stacklayout.h
        imgui_stacklayout_internal.h
        imgui_tables.cpp
        imgui_widgets.cpp
        imstb_rectpack.h imstb_textedit.h imstb_truetype.h
        misc/cpp/imgui_stdlib.cpp misc/cpp/imgui_stdlib.h
        misc/freetype/imgui_freetype.cpp misc/freetype/imgui_freetype.h
        backends/imgui_impl_sdl3.cpp backends/imgui_impl_sdl3.h
        backends/imgui_impl_sdlgpu3.cpp backends/imgui_impl_sdlgpu3.h
        backends/imgui_impl_sdlgpu3_shaders.h
        addons/implot/implot.cpp addons/implot/implot.h
        addons/implot/implot_internal.h addons/implot/implot_items.cpp
        addons/knobs/imgui-knobs.cpp addons/knobs/imgui-knobs.h
        addons/neo_sequencer/imgui_neo_internal.cpp addons/neo_sequencer/imgui_neo_internal.h
        addons/neo_sequencer/imgui_neo_sequencer.cpp addons/neo_sequencer/imgui_neo_sequencer.h
        addons/notify/ImGuiNotify.hpp
        addons/texteditor/TextEditor.cpp addons/texteditor/TextEditor.h
)

target_include_directories(imgui PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        addons/implot
        addons/knobs
        addons/neo_sequencer
        addons/notify
        addons/texteditor
)
target_compile_features(imgui PUBLIC cxx_std_20)
target_compile_definitions(imgui PUBLIC IMGUI_HAS_STACK_LAYOUT IMGUI_DEFINE_MATH_OPERATORS IMGUI_ENABLE_FREETYPE)
target_link_libraries(imgui PUBLIC SDL3::SDL3 freetype)
