cmake_minimum_required(VERSION 3.25)
project(motion LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(opencctv 0.1 REQUIRED)
find_package(OpenCV 4 REQUIRED COMPONENTS core imgproc video)

add_executable(motion main.cpp)
target_compile_options(motion PRIVATE -Wall -Wextra)
target_link_libraries(motion PRIVATE opencctv::opencctv ${OpenCV_LIBS})
install(TARGETS motion)
