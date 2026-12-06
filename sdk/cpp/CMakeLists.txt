cmake_minimum_required(VERSION 3.25)
project(opencctv VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(OPENCCTV_BUILD_TESTS "Build the SDK's unit tests" ${PROJECT_IS_TOP_LEVEL})

find_package(nlohmann_json 3 REQUIRED)
# FFmpeg's libraries encode, decode and carry the video. Plugins don't use them directly.
find_package(PkgConfig REQUIRED)
pkg_check_modules(OPENCCTV_FFMPEG REQUIRED IMPORTED_TARGET
  libavcodec libavformat libavutil libswscale)

# libopencctv: what every C++ plugin links to.
add_library(opencctv STATIC
  src/decoder.cpp src/encoder.cpp src/input.cpp src/node.cpp src/output.cpp src/stop.cpp)
add_library(opencctv::opencctv ALIAS opencctv)
target_include_directories(opencctv PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(opencctv PUBLIC cxx_std_20)  # plugins compile as C++20 too
target_link_libraries(opencctv
  PUBLIC nlohmann_json::nlohmann_json
  PRIVATE PkgConfig::OPENCCTV_FFMPEG)
target_compile_options(opencctv PRIVATE -Wall -Wextra -Wpedantic)

if(OPENCCTV_BUILD_TESTS)
  enable_testing()
  find_package(GTest REQUIRED)
  add_executable(opencctv_tests
    tests/decoder_test.cpp tests/encoder_test.cpp tests/frame_test.cpp tests/input_test.cpp
    tests/node_test.cpp tests/output_test.cpp tests/rtsp_test.cpp)
  # The tests also reach the SDK's internal headers in src/, such as the encoder's.
  target_include_directories(opencctv_tests PRIVATE src)
  target_link_libraries(opencctv_tests PRIVATE opencctv PkgConfig::OPENCCTV_FFMPEG GTest::gtest_main)
  target_compile_options(opencctv_tests PRIVATE -Wall -Wextra -Wpedantic)
  include(GoogleTest)
  gtest_discover_tests(opencctv_tests PROPERTIES TIMEOUT 60)

  # Integration tests need a MediaMTX: they skip unless OPENCCTV_TEST_MEDIAMTX is set.
  # Run them with: ctest --label-regex integration
  add_executable(opencctv_integration_tests tests/integration_test.cpp)
  target_link_libraries(opencctv_integration_tests PRIVATE opencctv GTest::gtest_main)
  target_compile_options(opencctv_integration_tests PRIVATE -Wall -Wextra -Wpedantic)
  gtest_discover_tests(opencctv_integration_tests PROPERTIES LABELS integration TIMEOUT 120)
endif()

# Installing lets a plugin's CMakeLists.txt say:
#   find_package(opencctv 0.1 REQUIRED)
#   target_link_libraries(my-plugin PRIVATE opencctv::opencctv)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS opencctv EXPORT opencctvTargets)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT opencctvTargets
  NAMESPACE opencctv::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/opencctv)
configure_package_config_file(cmake/opencctvConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/opencctvConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/opencctv)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/opencctvConfigVersion.cmake
  COMPATIBILITY SameMinorVersion)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/opencctvConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/opencctvConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/opencctv)
