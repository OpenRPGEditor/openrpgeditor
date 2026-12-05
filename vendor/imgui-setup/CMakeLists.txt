project(imgui-setup LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD 17)

add_library(imgui-setup STATIC
        ${implot_SOURCE_DIR}/implot.h ${implot_SOURCE_DIR}/implot.cpp
        ${implot_SOURCE_DIR}/implot_demo.cpp
        ${implot_SOURCE_DIR}/implot_internal.h ${implot_SOURCE_DIR}/implot_items.cpp
)

target_include_directories(imgui-setup PUBLIC ${implot_SOURCE_DIR})
target_compile_features(imgui-setup PRIVATE cxx_std_20)
target_link_libraries(imgui-setup PUBLIC imgui)
