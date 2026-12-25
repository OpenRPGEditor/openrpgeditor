# QuickJS-NG v0.18.0 (MIT). Use the four upstream engine sources directly.
# Keep the shell, native module helpers and quickjs-libc outside the editor.
ore_dependency(quickjs quickjs-ng/quickjs d7215b0ad3fc2c562e8317fd9bca058fd4863804
    SOURCE_SUBDIR ore-core-only)
add_library(ore_quickjs STATIC
    "${quickjs_SOURCE_DIR}/dtoa.c"
    "${quickjs_SOURCE_DIR}/libregexp.c"
    "${quickjs_SOURCE_DIR}/libunicode.c"
    "${quickjs_SOURCE_DIR}/quickjs.c")
target_include_directories(ore_quickjs SYSTEM PUBLIC "${quickjs_SOURCE_DIR}")
target_compile_features(ore_quickjs PRIVATE c_std_11)
target_compile_definitions(ore_quickjs PRIVATE _GNU_SOURCE)
if(WIN32)
    target_compile_definitions(ore_quickjs PRIVATE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(ore_quickjs PRIVATE Threads::Threads m)
endif()
set(ore_quickjs_license "${PROJECT_BINARY_DIR}/QuickJS-NG.LICENSE")
configure_file("${quickjs_SOURCE_DIR}/LICENSE" "${ore_quickjs_license}" COPYONLY)
