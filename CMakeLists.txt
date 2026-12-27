cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(Atlas VERSION 1.0.2)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

# Keep this PC's folder names (and so the Windows user name) out of the released file.
set(GEODE_BUNDLE_PDB OFF)
foreach(dir IN ITEMS "${CMAKE_CURRENT_SOURCE_DIR}" "$ENV{USERPROFILE}")
    if (NOT dir STREQUAL "" AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        file(TO_CMAKE_PATH "${dir}" dir_slash)
        file(TO_NATIVE_PATH "${dir_slash}" dir_native)
        add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/clang:-ffile-prefix-map=${dir_slash}=.>"
                            "$<$<COMPILE_LANGUAGE:C,CXX>:/clang:-ffile-prefix-map=${dir_native}=.>")
    endif()
endforeach()

add_library(${PROJECT_NAME} SHARED ${SOURCES})
target_link_options(${PROJECT_NAME} PRIVATE "/PDBALTPATH:quicksilver.atlas.pdb")

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Set the GEODE_SDK environment variable.")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

# fmt (used by Geode) would also build an optional C++20 module, which CMake 3.x cannot scan with clang-cl.
set(FMT_MODULE OFF CACHE BOOL "Atlas does not use the fmt module" FORCE)
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})
