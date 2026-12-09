cmake_minimum_required(VERSION 3.25)
project(my-plugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(opencctv 0.1 REQUIRED)
# Add the OpenCV modules your plugin uses, such as video or dnn, and their runtime packages
# to the Dockerfile.
find_package(OpenCV 4 REQUIRED COMPONENTS core imgproc)

add_executable(my-plugin main.cpp)
target_compile_options(my-plugin PRIVATE -Wall -Wextra)
target_link_libraries(my-plugin PRIVATE opencctv::opencctv ${OpenCV_LIBS})
install(TARGETS my-plugin)
