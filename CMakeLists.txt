######################################################################
# @author      : karl (karlsasssie@gmail.com)
# @file        : CMakeLists
# @created     : Friday Apr 07, 2023 15:39:05 CEST
######################################################################

cmake_minimum_required(VERSION 3.18)
project(vk-oidn-bench CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(FETCHCONTENT_QUIET OFF)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)
include(FetchContent)

# DEPENDENCIES:
# ====== FMT ======
include(cmake/fmt.cmake)
# ===== CUDA ======
find_package(CUDAToolkit REQUIRED)
# ===== GLFW ======
find_package(glfw3 3.4 REQUIRED)
# ==== VULKAN =====
find_package(Vulkan REQUIRED)
# ==== OIDN ======
set(OIDN_DEVICE_CPU ON CACHE BOOL "" FORCE)
set(OIDN_DEVICE_CUDA ON CACHE BOOL "" FORCE)
# set(OIDN_DEVICE_CUDA_API RuntimeShared CACHE STRING "" FORCE)
set(OIDN_DEVICE_SYCL OFF CACHE BOOL "" FORCE)
set(OIDN_DEVICE_HIP OFF CACHE BOOL "" FORCE)
set(OIDN_DEVICE_METAL OFF CACHE BOOL "" FORCE)
set(OIDN_APPS ON CACHE BOOL "" FORCE)
set(OIDN_FILTER_RT ON CACHE BOOL "" FORCE)
set(OIDN_FILTER_RTLIGHTMAP ON CACHE BOOL "" FORCE)

add_subdirectory(third_party/oidn)

message(STATUS "OIDN_DEVICE_CPU=${OIDN_DEVICE_CPU}")
message(STATUS "OIDN_DEVICE_CUDA=${OIDN_DEVICE_CUDA}")
message(STATUS "OIDN_DEVICE_CUDA_API=${OIDN_DEVICE_CUDA_API}")


add_executable(vk_oidn_bench
  ${CMAKE_CURRENT_SOURCE_DIR}/cradle/main.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/cradle/context.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/cradle/buffer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/cradle/pipeline.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/cradle/window.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/cradle/image.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/oidn.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/app.cpp
)

target_include_directories(vk_oidn_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(vk_oidn_bench
    PRIVATE
        Vulkan::Vulkan
        OpenImageDenoise
        CUDA::cudart
        fmt
        glfw
)

target_compile_definitions(vk_oidn_bench PRIVATE
  VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1)


target_compile_features(vk_oidn_bench PRIVATE cxx_std_20)


