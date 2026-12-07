cmake_minimum_required(VERSION 3.25)
project(test-pattern LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(opencctv 0.1 REQUIRED)
find_package(OpenCV 4 REQUIRED COMPONENTS core imgproc)

add_executable(test-pattern main.cpp)
target_compile_options(test-pattern PRIVATE -Wall -Wextra)
target_link_libraries(test-pattern PRIVATE opencctv::opencctv ${OpenCV_LIBS})
install(TARGETS test-pattern)
