add_library(rubymarshal STATIC Marshal.cpp)
add_library(rubymarshal::rubymarshal ALIAS rubymarshal)
target_compile_features(rubymarshal PUBLIC cxx_std_23)
target_include_directories(rubymarshal PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
