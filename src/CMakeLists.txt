include_directories("${CMAKE_CURRENT_SOURCE_DIR}")

add_subdirectory(foundation)
add_subdirectory(math)
add_subdirectory(imageproc)
add_subdirectory(dewarping)
add_subdirectory(core)
add_subdirectory(app)

if (BUILD_TESTS)
  add_subdirectory(qt_tests)
  # Production code names no test class as friend and includes no *TestAccess.h (no build needed).
  add_test(NAME test_access_isolation_checks
           COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                   -P ${CMAKE_SOURCE_DIR}/cmake/CheckTestAccessIsolation.cmake)
endif()