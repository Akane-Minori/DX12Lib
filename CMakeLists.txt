cmake_minimum_required(VERSION 3.20)
project(DX12Lib)

if (MSVC)
    add_compile_options(/utf-8)
endif()

include(FetchContent)
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
)
FetchContent_MakeAvailable(glfw)


add_executable(DX12Library "source/main.cpp")
target_link_libraries(DX12Library PRIVATE glfw d3d12 dxgi)