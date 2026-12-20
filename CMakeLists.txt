cmake_minimum_required(VERSION 3.25)
include(cmake/AppleBuild.cmake)
project(OpenRPGEditor VERSION 0.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
enable_testing()

include(vendor/Dependencies.cmake)
add_subdirectory(src)
