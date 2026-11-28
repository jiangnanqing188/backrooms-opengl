cmake_minimum_required(VERSION 3.16)
project(Backrooms LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 课程环境包自带 GLFW 源码，直接随仓库构建。
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/glfw-3.4)

add_library(glad STATIC vendor/glad/src/glad.c)
target_include_directories(glad PUBLIC vendor/glad/include)

find_package(ZLIB REQUIRED)

add_executable(backrooms
  src/main.cpp
  src/World.cpp
  src/Png.cpp)
target_include_directories(backrooms PRIVATE include vendor/glm)
target_link_libraries(backrooms PRIVATE glfw glad ZLIB::ZLIB)

# 运行时从磁盘读取 GLSL；保持 shaders/ 与可执行文件相对位置可解析。
add_custom_command(TARGET backrooms POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/shaders
          $<TARGET_FILE_DIR:backrooms>/shaders)
