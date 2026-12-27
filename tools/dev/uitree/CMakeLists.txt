# Test-only (tools/dev/click-round.py): built by hand with build.sh, not part of the packages.
cmake_minimum_required(VERSION 3.22)
project(uitree LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Quick Widgets DBus)
add_library(uitree MODULE uitree.cpp)
target_link_libraries(uitree PRIVATE Qt6::Quick Qt6::Widgets Qt6::DBus)
set_target_properties(uitree PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins/generic)
