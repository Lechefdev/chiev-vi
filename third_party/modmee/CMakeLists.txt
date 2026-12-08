cmake_minimum_required(VERSION 3.20)
project(lucia_mandy CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(VISE_SDK "" CACHE PATH "VISE SDK include dir")

# The VISE plugin: a small loader that runs the core from a copy and reloads it when it changes.
add_library(lucia_mandy MODULE src/loader.cpp)
set_target_properties(lucia_mandy PROPERTIES PREFIX "" SUFFIX ".asi")

# The mod itself: the Mandy swap (LOOK_ONLY leaves out parts that are not in this package).
add_library(lucia_mandy_core MODULE src/plugin.cpp)
set_target_properties(lucia_mandy_core PROPERTIES PREFIX "" SUFFIX ".dll")
target_compile_definitions(lucia_mandy_core PRIVATE LOOK_ONLY)

foreach(t lucia_mandy lucia_mandy_core)
  target_include_directories(${t} PRIVATE ${VISE_SDK} src)
  target_compile_options(${t} PRIVATE /W3 /EHa /utf-8 /bigobj)
  target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS)
  set_property(TARGET ${t} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
endforeach()
