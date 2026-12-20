cmake_minimum_required(VERSION 3.14...3.22)
project(server_client VERSION 1.0 LANGUAGES C CXX)

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/CPM.cmake)

# ---- Dependencies ----
CPMAddPackage(NAME Histogram SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)

add_executable(Server ${CMAKE_CURRENT_SOURCE_DIR}/server_sharedhistograms.cpp)
target_link_libraries(Server PRIVATE OCL::Histogram)
set_target_properties(Server PROPERTIES CXX_STANDARD 20)

