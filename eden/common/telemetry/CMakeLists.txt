# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

set(logging_headers
  DynamicEvent.h
  LogEvent.h
  NullStructuredLogger.h
  SessionId.h
  SessionInfo.h
  StructuredLogger.h
)
set(logging_sources
  DynamicEvent.cpp
  SessionId.cpp
  SessionInfo.cpp
  StructuredLogger.cpp
)

add_library(edencommon_logging ${logging_headers} ${logging_sources})
add_library(edencommon::edencommon_logging ALIAS edencommon_logging)
target_link_libraries(edencommon_logging PUBLIC edencommon_utils Folly::folly)
target_include_directories(edencommon_logging PUBLIC
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:${INCLUDE_INSTALL_DIR}>
)

set(telemetry_targets edencommon_logging)
if (EDENCOMMON_BUILD_TELEMETRY)
  file(GLOB telemetry_headers
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS *.h)
  file(GLOB telemetry_sources
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS *.cpp)
  list(REMOVE_ITEM telemetry_headers ${logging_headers})
  list(REMOVE_ITEM telemetry_sources ${logging_sources})

  add_library(edencommon_telemetry ${telemetry_headers} ${telemetry_sources})
  add_library(edencommon::edencommon_telemetry ALIAS edencommon_telemetry)
  target_link_libraries(edencommon_telemetry PUBLIC
    edencommon_logging
    edencommon_utils
    FBThrift::thriftcpp2
    fb303::fb303
    Folly::folly
  )
  list(APPEND telemetry_targets edencommon_telemetry)
endif()

if (BUILD_TESTS)
  add_executable(dynamic_event_test test/DynamicEventTest.cpp)
  target_link_libraries(dynamic_event_test PRIVATE
    edencommon_logging
    ${LIBGMOCK_LIBRARIES}
  )
  gtest_discover_tests(dynamic_event_test)
endif()

if (edencommon_skip_install)
  return()
endif()

install(
  TARGETS ${telemetry_targets}
  EXPORT edencommon-exports
  LIBRARY DESTINATION "${LIB_INSTALL_DIR}"
  ARCHIVE DESTINATION "${LIB_INSTALL_DIR}"
)

install(
  FILES ${logging_headers} ${telemetry_headers}
  DESTINATION ${INCLUDE_INSTALL_DIR}/eden/common/telemetry
)
