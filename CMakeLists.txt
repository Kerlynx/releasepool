cmake_minimum_required(VERSION 3.23)

project(releasepool
  VERSION 0.2.0
  DESCRIPTION "A small, single-threaded memory pool for C"
  LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)

# Static by default; pass -DBUILD_SHARED_LIBS=ON for a shared library.
add_library(releasepool)
add_library(releasepool::releasepool ALIAS releasepool)

target_sources(releasepool
  PRIVATE
    releasepool.c
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS
      include
    FILES
      include/releasepool.h
      include/autoreleasepool.h
)

set_target_properties(releasepool PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)

# Smoke test.
if(BUILD_TESTING)
  add_executable(releasepool_test test.c)
  target_link_libraries(releasepool_test PRIVATE releasepool)
  add_test(NAME releasepool_test COMMAND releasepool_test)
endif()

# Install the library and header.
install(TARGETS releasepool
  EXPORT releasepoolTargets
  FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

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
