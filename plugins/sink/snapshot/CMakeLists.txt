cmake_minimum_required(VERSION 3.25)
project(snapshot LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(opencctv 0.1 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(TURBOJPEG REQUIRED IMPORTED_TARGET libturbojpeg)

add_executable(snapshot main.cpp)
target_compile_options(snapshot PRIVATE -Wall -Wextra)
target_link_libraries(snapshot PRIVATE opencctv::opencctv PkgConfig::TURBOJPEG)
install(TARGETS snapshot)
