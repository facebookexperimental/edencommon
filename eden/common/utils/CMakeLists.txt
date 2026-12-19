# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.


# We use a conglomerate utils target because external dependents will have to
# build the whole eden package, even if they only need one piece from utils.
# Since there is not really a notion of partial builds, we just use one target
# for all of the utility libraries for edencommon because it makes things a lot
# easier.

file(GLOB utils_headers CONFIGURE_DEPENDS *.h)
file(GLOB utils_sources CONFIGURE_DEPENDS *.cpp)

file(GLOB windows_headers CONFIGURE_DEPENDS windows/*.h)
file(GLOB windows_sources CONFIGURE_DEPENDS windows/*.cpp)

if (WIN32)
  list(
    REMOVE_ITEM utils_headers
    ${CMAKE_CURRENT_SOURCE_DIR}/XAttr.h
  )
  list(
    REMOVE_ITEM utils_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/XAttr.cpp
  )
endif()

add_library(
  edencommon_utils
    ${utils_headers}
    ${utils_sources}
    ${windows_headers}
    ${windows_sources})
add_library(edencommon::edencommon_utils ALIAS edencommon_utils)

target_link_libraries(
  edencommon_utils
  PUBLIC
    Folly::folly
    Boost::filesystem
)

if (WIN32)
  target_link_libraries(
    edencommon_utils
    PUBLIC
      Userenv.lib
      Rpcrt4.lib
      dbghelp.lib
  )
endif()

target_include_directories(
  edencommon_utils
  PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${INCLUDE_INSTALL_DIR}>
)

if (BUILD_TESTS)
  add_subdirectory(test)
endif()

if (edencommon_skip_install)
  return()
endif()

install(
  TARGETS edencommon_utils
  EXPORT edencommon-exports
  LIBRARY DESTINATION "${LIB_INSTALL_DIR}"
  ARCHIVE DESTINATION "${LIB_INSTALL_DIR}"
)

install(
  FILES ${utils_headers}
  DESTINATION ${INCLUDE_INSTALL_DIR}/eden/common/utils
)
install(
  FILES ${windows_headers}
  DESTINATION ${INCLUDE_INSTALL_DIR}/eden/common/utils/windows
)
