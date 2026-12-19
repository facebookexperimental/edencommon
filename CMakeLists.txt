# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.


# Cmake Project setup
cmake_minimum_required(VERSION 3.17 FATAL_ERROR)
set_property(GLOBAL PROPERTY GLOBAL_DEPENDS_NO_CYCLES ON)

project("edencommon" LANGUAGES CXX C)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 20)
  message(STATUS "setting C++ standard to C++${CMAKE_CXX_STANDARD}")
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Explicitly enable coroutine support, since GCC does not enable it
# by default when targeting C++17.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fcoroutines>)
endif()

if (WIN32)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DSTRICT")
endif()

# Setup directories for build and install
set(INCLUDE_INSTALL_DIR include CACHE STRING
    "The subdirectory where header files should be installed")
set(LIB_INSTALL_DIR lib CACHE STRING
    "The subdirectory where libraries should be installed")
set(CMAKE_INSTALL_DIR lib/cmake/edencommon CACHE STRING
    "The subdirectory where CMake package config files should be installed")


# CMake include directories
set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/CMake"
  # For shipit-transformed builds
  "${CMAKE_CURRENT_SOURCE_DIR}/build/fbcode_builder/CMake"
  ${CMAKE_MODULE_PATH})

include(FBCompilerSettings)
include(FBFetchFromManifest)
fb_fetch_as_of_head()

find_package(Gflags REQUIRED)
include_directories(${GFLAGS_INCLUDE_DIR})

# Folly fetches only the Boost libraries requested by its parent.
list(APPEND BOOST_INCLUDE_LIBRARIES filesystem)
fb_find_or_fetch(folly)
include_directories(${FOLLY_INCLUDE_DIR})

find_package(Boost 1.69.0 REQUIRED COMPONENTS filesystem)
find_package(fmt CONFIG REQUIRED)

set(edencommon_deps Folly::folly)
option(EDENCOMMON_BUILD_TELEMETRY "Build the fb303-backed telemetry library" ON)
if (EDENCOMMON_BUILD_TELEMETRY)
  fb_find_or_fetch(fizz)
  fb_find_or_fetch(wangle)
  include_directories(${WANGLE_INCLUDE_DIR})
  fb_find_or_fetch(FBThrift)
  include_directories(${FBTHRIFT_INCLUDE_DIR})
  fb_find_or_fetch(fb303)
  include_directories(${FB303_INCLUDE_DIR})
  list(APPEND edencommon_deps FBThrift::thriftcpp2 fb303::fb303)
endif()

# Fetched targets have no install export. A parent still includes our
# cmake_install.cmake, so leave that script in place even with nothing to install.
set(edencommon_skip_install "${CMAKE_SKIP_INSTALL_RULES}")
foreach(dep IN LISTS edencommon_deps)
  get_target_property(imported ${dep} IMPORTED)
  if (NOT imported AND NOT edencommon_skip_install)
    message(STATUS "Skipping edencommon install because ${dep} is built from source")
    set(edencommon_skip_install ON)
    break()
  endif()
endforeach()

# A parent project's BUILD_TESTS is for its own tests.
if (NOT CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(BUILD_TESTS OFF)
endif()

# Projects that use edencommon link the test harness into their own tests, so
# build it whenever GMock is available, even without edencommon's tests.
if (BUILD_TESTS)
  find_package(GMock MODULE REQUIRED)
  include(GoogleTest)
  enable_testing()
else()
  find_package(GMock MODULE QUIET)
endif()
if (LIBGMOCK_FOUND)
  include_directories(${GMOCK_INCLUDEDIR} ${LIBGMOCK_INCLUDE_DIR})
endif()

add_subdirectory(eden/common/os)
if (EDENCOMMON_BUILD_TELEMETRY)
  add_subdirectory(eden/common/telemetry)
endif()
if (LIBGMOCK_FOUND)
  add_subdirectory(eden/common/testharness)
endif()
add_subdirectory(eden/common/utils)

configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/CMake/eden-config.h.in
  ${CMAKE_CURRENT_SOURCE_DIR}/eden/common/eden-config.h
)

if (edencommon_skip_install)
  return()
endif()

# Install our own CMake package files for dependent projects.
include(CMakePackageConfigHelpers)
configure_package_config_file(
  CMake/edencommon-config.cmake.in
  edencommon-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_DIR}
  PATH_VARS
    CMAKE_INSTALL_DIR
)
install(
  FILES ${CMAKE_CURRENT_BINARY_DIR}/edencommon-config.cmake
  DESTINATION ${CMAKE_INSTALL_DIR}
)

install(
  EXPORT edencommon-exports
  FILE edencommon-targets.cmake
  NAMESPACE edencommon::
  DESTINATION ${CMAKE_INSTALL_DIR}
)
