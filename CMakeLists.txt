cmake_minimum_required(VERSION 3.16)

project(releasepool
  VERSION 0.2.0
  DESCRIPTION "A small, single-threaded memory pool for C"
  LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Static by default; pass -DBUILD_SHARED_LIBS=ON for a shared library.
add_library(releasepool releasepool.c)
add_library(releasepool::releasepool ALIAS releasepool)

target_include_directories(releasepool PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")

set_target_properties(releasepool PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)

# Smoke test.
option(RELEASEPOOL_BUILD_TESTS "Build the test program" ON)
if(RELEASEPOOL_BUILD_TESTS)
  add_executable(releasepool_test test.c)
  target_link_libraries(releasepool_test PRIVATE releasepool)
endif()

# Install the library and header.
install(TARGETS releasepool
  EXPORT releasepoolTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES releasepool.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

# CMake package so consumers can use find_package(releasepool CONFIG).
install(EXPORT releasepoolTargets
  FILE releasepoolTargets.cmake
  NAMESPACE releasepool::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/releasepool)

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/releasepoolConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/releasepoolConfig.cmake"
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/releasepool)

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/releasepoolConfigVersion.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)

install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/releasepoolConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/releasepoolConfigVersion.cmake"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/releasepool)

# pkg-config file so consumers can use pkg-config.
configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/releasepool.pc.in"
  "${CMAKE_CURRENT_BINARY_DIR}/releasepool.pc"
  @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/releasepool.pc"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
