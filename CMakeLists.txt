cmake_minimum_required(VERSION 3.20)
project(DX12Lib)

# 文字コードの指定。add_compile_options は「この行より後に作る対象」にしか効かないので、先頭に置く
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

FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
)
FetchContent_MakeAvailable(stb)

FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        0.11.25
)
FetchContent_MakeAvailable(miniaudio)

FetchContent_Declare(
   spine-cpp
   GIT_REPOSITORY https://github.com/esotericsoftware/spine-runtimes.git
   GIT_TAG 4.3
   SOURCE_SUBDIR spine-cpp
)
FetchContent_MakeAvailable(spine-cpp)

if(WIN32)
    FetchContent_Declare(
        win-iconv
        GIT_REPOSITORY https://github.com/win-iconv/win-iconv.git
        GIT_TAG        v0.0.8
        SOURCE_SUBDIR  nonexistent
    )
    FetchContent_MakeAvailable(win-iconv)
endif()

find_program(FXC_EXECUTABLE fxc)
if (NOT FXC_EXECUTABLE)
    message(FATAL_ERROR "fxc.exeが見つかりません。Visual StudioのDeveloper Command Promptから実行してください。")
endif()

# ここからHLSL
set(SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/source/graphic/shaders")
set(SHADER_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated_shaders")
file(MAKE_DIRECTORY ${SHADER_GEN_DIR})

# HLSLファイルの1エントリーポイントを、バイト配列を持つヘッダーファイルに変換する関数
function(compile_hlsl SHADER_FILE ENTRY_POINT SHADER_PROFILE VAR_NAME OUTPUT_HEADER)
    add_custom_command(
        OUTPUT ${OUTPUT_HEADER}
        COMMAND ${FXC_EXECUTABLE} /nologo /T ${SHADER_PROFILE} /E ${ENTRY_POINT}
                /Vn ${VAR_NAME} /Fh ${OUTPUT_HEADER} ${SHADER_FILE}
        DEPENDS ${SHADER_FILE}
        COMMENT "Compiling ${SHADER_FILE} [${ENTRY_POINT}]"
    )
endfunction()

compile_hlsl("${SHADER_DIR}/primitive.hlsl" VSMain vs_5_0 g_PrimitiveVS "${SHADER_GEN_DIR}/primitive_vs.h")
compile_hlsl("${SHADER_DIR}/primitive.hlsl" PSMain ps_5_0 g_PrimitivePS "${SHADER_GEN_DIR}/primitive_ps.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"     VSMain vs_5_0 g_ImageVS     "${SHADER_GEN_DIR}/image_vs.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"     PSMain ps_5_0 g_ImagePS     "${SHADER_GEN_DIR}/image_ps.h")

add_custom_target(CompileShaders DEPENDS
    "${SHADER_GEN_DIR}/primitive_vs.h" "${SHADER_GEN_DIR}/primitive_ps.h"
    "${SHADER_GEN_DIR}/image_vs.h"     "${SHADER_GEN_DIR}/image_ps.h"
)

# インクルード
add_library(DX12Library STATIC

    "source/system/system.cpp"
    "source/system/random.cpp"
    "source/system/clock.cpp"
    "source/system/charcode/charcode.cpp"
    "source/system/log/log.cpp"
    "source/system/handle/handle.cpp"
    "source/system/handle/async_load.cpp"
    "source/system/handle/async_loader.cpp"

    "source/window/window.cpp"
    "source/window/input/input.cpp"
    "source/window/input/input_glfw.cpp"

    "source/graphic/graphic.cpp"
    "source/graphic/primitive/primitive.cpp"
    "source/graphic/primitive/primitive_init.cpp"
    "source/graphic/image/image.cpp"
    "source/graphic/image/image_init.cpp"
    "source/graphic/text/text.cpp"
    "source/graphic/draw_setting/draw_setting.cpp"
    "source/graphic/screen/screen.cpp"
    "source/graphic/screen/screen_base.cpp"
    
    "source/sound/sound.cpp")
add_dependencies(DX12Library CompileShaders)

if(WIN32)
    target_sources(DX12Library PRIVATE "${win-iconv_SOURCE_DIR}/win_iconv.c")
    target_include_directories(DX12Library PRIVATE "${win-iconv_SOURCE_DIR}")
    target_link_libraries(DX12Library PRIVATE winmm)
endif()

target_include_directories(DX12Library PUBLIC "source")
target_include_directories(DX12Library PRIVATE "${SHADER_GEN_DIR}")
target_include_directories(DX12Library PRIVATE "${stb_SOURCE_DIR}" "${SHADER_GEN_DIR}")
target_link_libraries(DX12Library PRIVATE glfw d3d12 dxgi miniaudio spine-cpp)

add_executable(DX12LibTest "source/main.cpp")
target_link_libraries(DX12LibTest PRIVATE DX12Library)

# ハンドル管理（system_test.cpp）の単体テスト。グラフィック側に依存しない
find_package(Threads REQUIRED)
add_executable(DX12HandleTest
    "source/system/handle/system_test.cpp"
    "source/system/handle/handle.cpp"
    "source/system/handle/async_load.cpp"
    "source/system/handle/async_loader.cpp"
    "source/system/random.cpp"
    "source/system/charcode/charcode.cpp"
    "source/system/log/log.cpp"
    "source/window/input/input.cpp"
    "source/system/clock.cpp")
target_include_directories(DX12HandleTest PRIVATE "source")
if(WIN32)
    target_sources(DX12HandleTest PRIVATE "${win-iconv_SOURCE_DIR}/win_iconv.c")
    target_include_directories(DX12HandleTest PRIVATE "${win-iconv_SOURCE_DIR}")
endif()
target_link_libraries(DX12HandleTest PRIVATE Threads::Threads)
enable_testing()
add_test(NAME HandleTest COMMAND DX12HandleTest)


