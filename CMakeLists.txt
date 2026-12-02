cmake_minimum_required(VERSION 3.16)

project(releasepool
  VERSION 0.1.0
  DESCRIPTION "A small, single-threaded memory pool for C"
  LANGUAGES C)

include(GNUInstallDirs)

# Static or shared, selected via the standard BUILD_SHARED_LIBS flag.
add_library(releasepool releasepool.c)
add_library(releasepool::releasepool ALIAS releasepool)

target_include_directories(releasepool PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")

set_target_properties(releasepool PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)

# Debug build: enable canary + magic checks (compiled into releasepool.c only;
# it does not affect the public API or ABI).
option(RELEASEPOOL_DEBUG "Enable pool debug checks" OFF)
if(RELEASEPOOL_DEBUG)
  target_compile_definitions(releasepool PRIVATE RELEASEPOOL_DEBUG)
endif()

# Example / smoke test.
option(RELEASEPOOL_BUILD_EXAMPLES "Build the example program" ON)
if(RELEASEPOOL_BUILD_EXAMPLES)
  add_executable(releasepool_example example.c)
  target_link_libraries(releasepool_example PRIVATE releasepool)
endif()

# Install rules + CMake package export.
install(TARGETS releasepool
  EXPORT releasepoolTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES releasepool.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT releasepoolTargets
  FILE releasepoolTargets.cmake
  NAMESPACE releasepool::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/releasepool)
