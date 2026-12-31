# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

# Consumer project for ../CMakeLists.txt, which configures it once per CASE.
cmake_minimum_required(VERSION 3.17)
project(edencommon_config_consumer LANGUAGES NONE)

# Search only CMAKE_PREFIX_PATH, and load the stub BoostConfig.cmake rather
# than FindBoost.
set(CMAKE_FIND_USE_CMAKE_ENVIRONMENT_PATH OFF)
set(CMAKE_FIND_USE_SYSTEM_ENVIRONMENT_PATH OFF)
set(CMAKE_FIND_USE_CMAKE_SYSTEM_PATH OFF)
set(CMAKE_FIND_USE_PACKAGE_REGISTRY OFF)
set(CMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY OFF)
set(CMAKE_FIND_USE_PACKAGE_ROOT_PATH OFF)
set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)

if(CASE STREQUAL "folly_missing")
  # No folly package and no Folly::folly target: edencommon must not be found.
  find_package(edencommon CONFIG)
  if(edencommon_FOUND OR NOT edencommon_NOT_FOUND_MESSAGE MATCHES "dependency folly")
    message(FATAL_ERROR "edencommon was found without folly")
  endif()
  return()
endif()

if(CASE STREQUAL "folly_first")
  find_package(folly CONFIG REQUIRED)
elseif(CASE STREQUAL "folly_target")
  # A parent project that builds folly itself has the target but no package.
  add_library(folly INTERFACE)
  add_library(Folly::folly ALIAS folly)
endif()

find_package(edencommon CONFIG REQUIRED)

if(CASE STREQUAL "edencommon_first")
  find_package(folly CONFIG REQUIRED)
endif()

foreach(target IN ITEMS edencommon::edencommon_utils Folly::folly Boost::filesystem)
  if(NOT TARGET ${target})
    message(FATAL_ERROR "${target} is not defined")
  endif()
endforeach()
