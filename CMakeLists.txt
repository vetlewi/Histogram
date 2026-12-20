cmake_minimum_required(VERSION 3.15)
project(Histogram VERSION 3.0.0 LANGUAGES C CXX)

include(cmake/CPM.cmake)

# PackageProject.cmake will be used to make our target installable
CPMAddPackage(NAME PackageProject.cmake SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/cmake/PackageProject.cmake)

find_package(Threads REQUIRED)

# NoROOTo writes the ROOT files; ROOT itself is not needed.
# To build against a local checkout, configure with -DCPM_NoROOTo_SOURCE=/path/to/NoROOTo
CPMAddPackage(
        NAME NoROOTo
        VERSION 0.2.0
        GITHUB_REPOSITORY vetlewi/NoROOTo
        # After v0.2.0: accepts axes like [0, 0], as ROOT does.
        GIT_TAG 755e562081c2607151a9c34320d80026b3fc9e1e
)

# ---- Add source files ----
set(headers
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/Histogram1D.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/Histogram2D.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/Histogram3D.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/Histograms.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/MamaWriter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/RootWriter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/SharedHistograms.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/ThreadSafeHistograms.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/histogram/internal/SharedMemoryBackend.h
)
set(sources
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/Histogram1D.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/Histogram2D.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/Histogram3D.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/Histograms.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/MamaWriter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/RootWriter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/SharedHistograms.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/histogram/internal/SharedMemoryBackendPosix.cpp
)

add_library(${PROJECT_NAME} ${headers} ${sources})

set_target_properties(Histogram PROPERTIES CXX_STANDARD 17 POSITION_INDEPENDENT_CODE ON)
# The headers need C++17 too (std::data, class template argument deduction).
target_compile_features(Histogram PUBLIC cxx_std_17)

target_include_directories(Histogram
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/${PROJECT_NAME}-${PROJECT_VERSION}>
    PRIVATE
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include/histogram>
)

# PUBLIC: RootWriter::Write can take a noroot::Directory.
target_link_libraries(Histogram PUBLIC NoROOTo::NoROOTo)


# ---- Create an installable target ----
# this allows users to install and find the library via `find_package()`.

# the location where the project's version header will be placed should match the project's regular
# header paths
string(TOLOWER ${PROJECT_NAME}/version.h VERSION_HEADER_LOCATION)

packageProject(
        NAME ${PROJECT_NAME}
        VERSION ${PROJECT_VERSION}
        NAMESPACE OCL
        BINARY_DIR ${PROJECT_BINARY_DIR}
        INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include
        INCLUDE_DESTINATION include/${PROJECT_NAME}-${PROJECT_VERSION}
        VERSION_HEADER "${VERSION_HEADER_LOCATION}"
        COMPATIBILITY SameMajorVersion
        DEPENDENCIES "NoROOTo 0.2.0"
)