cmake_minimum_required(VERSION 3.20)
project(DX12Lib)
# ランタイムは DxLib の手順に合わせて /MT( Debug は /MTd )。Debug の .lib には _d を付ける
# FetchContent で取り込むライブラリにも効くように、ここで指定する
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
set(CMAKE_DEBUG_POSTFIX "_d")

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
compile_hlsl("${SHADER_DIR}/primitive.hlsl"    PSMain_1 ps_5_0 g_PrimitivePS1 "${SHADER_GEN_DIR}/primitive_ps_1.h")
compile_hlsl("${SHADER_DIR}/primitive.hlsl"    PSMain_2 ps_5_0 g_PrimitivePS2 "${SHADER_GEN_DIR}/primitive_ps_2.h")
compile_hlsl("${SHADER_DIR}/primitive.hlsl"    PSMain_3 ps_5_0 g_PrimitivePS3 "${SHADER_GEN_DIR}/primitive_ps_3.h")
compile_hlsl("${SHADER_DIR}/primitive.hlsl"    PSMain_4 ps_5_0 g_PrimitivePS4 "${SHADER_GEN_DIR}/primitive_ps_4.h")
compile_hlsl("${SHADER_DIR}/primitive.hlsl"    PSMain_5 ps_5_0 g_PrimitivePS5 "${SHADER_GEN_DIR}/primitive_ps_5.h")
compile_hlsl("${SHADER_DIR}/primitive.hlsl"    PSMain_6 ps_5_0 g_PrimitivePS6 "${SHADER_GEN_DIR}/primitive_ps_6.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"     VSMain vs_5_0 g_ImageVS     "${SHADER_GEN_DIR}/image_vs.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"     PSMain ps_5_0 g_ImagePS     "${SHADER_GEN_DIR}/image_ps.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"    PSMain_1 ps_5_0 g_ImagePS1 "${SHADER_GEN_DIR}/image_ps_1.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"    PSMain_2 ps_5_0 g_ImagePS2 "${SHADER_GEN_DIR}/image_ps_2.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"    PSMain_3 ps_5_0 g_ImagePS3 "${SHADER_GEN_DIR}/image_ps_3.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"    PSMain_4 ps_5_0 g_ImagePS4 "${SHADER_GEN_DIR}/image_ps_4.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"    PSMain_5 ps_5_0 g_ImagePS5 "${SHADER_GEN_DIR}/image_ps_5.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"    PSMain_6 ps_5_0 g_ImagePS6 "${SHADER_GEN_DIR}/image_ps_6.h")
compile_hlsl("${SHADER_DIR}/image.hlsl"     PSSimple ps_5_0 g_ImageSimplePS "${SHADER_GEN_DIR}/image_simple_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    VSMain vs_5_0 g_FilterVS    "${SHADER_GEN_DIR}/filter_vs.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSMain ps_5_0 g_FilterPS    "${SHADER_GEN_DIR}/filter_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSGauss4 ps_5_0 g_FilterGauss4PS "${SHADER_GEN_DIR}/filter_gauss4_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSGauss8 ps_5_0 g_FilterGauss8PS "${SHADER_GEN_DIR}/filter_gauss8_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSGauss16 ps_5_0 g_FilterGauss16PS "${SHADER_GEN_DIR}/filter_gauss16_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_0 ps_5_0 g_FilterBlend0PS "${SHADER_GEN_DIR}/filter_blend_0_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_1 ps_5_0 g_FilterBlend1PS "${SHADER_GEN_DIR}/filter_blend_1_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_2 ps_5_0 g_FilterBlend2PS "${SHADER_GEN_DIR}/filter_blend_2_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_3 ps_5_0 g_FilterBlend3PS "${SHADER_GEN_DIR}/filter_blend_3_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_4 ps_5_0 g_FilterBlend4PS "${SHADER_GEN_DIR}/filter_blend_4_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_5 ps_5_0 g_FilterBlend5PS "${SHADER_GEN_DIR}/filter_blend_5_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_6 ps_5_0 g_FilterBlend6PS "${SHADER_GEN_DIR}/filter_blend_6_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_7 ps_5_0 g_FilterBlend7PS "${SHADER_GEN_DIR}/filter_blend_7_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_8 ps_5_0 g_FilterBlend8PS "${SHADER_GEN_DIR}/filter_blend_8_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_9 ps_5_0 g_FilterBlend9PS "${SHADER_GEN_DIR}/filter_blend_9_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_10 ps_5_0 g_FilterBlend10PS "${SHADER_GEN_DIR}/filter_blend_10_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_11 ps_5_0 g_FilterBlend11PS "${SHADER_GEN_DIR}/filter_blend_11_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_12 ps_5_0 g_FilterBlend12PS "${SHADER_GEN_DIR}/filter_blend_12_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_13 ps_5_0 g_FilterBlend13PS "${SHADER_GEN_DIR}/filter_blend_13_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_14 ps_5_0 g_FilterBlend14PS "${SHADER_GEN_DIR}/filter_blend_14_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_15 ps_5_0 g_FilterBlend15PS "${SHADER_GEN_DIR}/filter_blend_15_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_16 ps_5_0 g_FilterBlend16PS "${SHADER_GEN_DIR}/filter_blend_16_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSBlend_34 ps_5_0 g_FilterBlend34PS "${SHADER_GEN_DIR}/filter_blend_34_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_0 ps_5_0 g_FilterSimple0PS "${SHADER_GEN_DIR}/filter_simple_0_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_4 ps_5_0 g_FilterSimple4PS "${SHADER_GEN_DIR}/filter_simple_4_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_5 ps_5_0 g_FilterSimple5PS "${SHADER_GEN_DIR}/filter_simple_5_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_6 ps_5_0 g_FilterSimple6PS "${SHADER_GEN_DIR}/filter_simple_6_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_7 ps_5_0 g_FilterSimple7PS "${SHADER_GEN_DIR}/filter_simple_7_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_8 ps_5_0 g_FilterSimple8PS "${SHADER_GEN_DIR}/filter_simple_8_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_10 ps_5_0 g_FilterSimple10PS "${SHADER_GEN_DIR}/filter_simple_10_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_12 ps_5_0 g_FilterSimple12PS "${SHADER_GEN_DIR}/filter_simple_12_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_13 ps_5_0 g_FilterSimple13PS "${SHADER_GEN_DIR}/filter_simple_13_ps.h")
compile_hlsl("${SHADER_DIR}/filter.hlsl"    PSSimple_21 ps_5_0 g_FilterSimple21PS "${SHADER_GEN_DIR}/filter_simple_21_ps.h")
compile_hlsl("${SHADER_DIR}/mask.hlsl"      VSMain vs_5_0 g_MaskVS      "${SHADER_GEN_DIR}/mask_vs.h")
compile_hlsl("${SHADER_DIR}/mask.hlsl"      PSMain ps_5_0 g_MaskPS      "${SHADER_GEN_DIR}/mask_ps.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"   VSMain vs_5_0 g_PolyVS      "${SHADER_GEN_DIR}/polygon_vs.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"   PSMain ps_5_0 g_PolyPS      "${SHADER_GEN_DIR}/polygon_ps.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"    PSMain_1 ps_5_0 g_PolyPS1 "${SHADER_GEN_DIR}/polygon_ps_1.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"    PSMain_2 ps_5_0 g_PolyPS2 "${SHADER_GEN_DIR}/polygon_ps_2.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"    PSMain_3 ps_5_0 g_PolyPS3 "${SHADER_GEN_DIR}/polygon_ps_3.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"    PSMain_4 ps_5_0 g_PolyPS4 "${SHADER_GEN_DIR}/polygon_ps_4.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"    PSMain_5 ps_5_0 g_PolyPS5 "${SHADER_GEN_DIR}/polygon_ps_5.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl"    PSMain_6 ps_5_0 g_PolyPS6 "${SHADER_GEN_DIR}/polygon_ps_6.h")
compile_hlsl("${CMAKE_CURRENT_SOURCE_DIR}/source/graphic/3d/shaders/polygon_3d.hlsl" VSMain vs_5_0 g_Polygon3DVS "${SHADER_GEN_DIR}/polygon_3d_vs.h")
compile_hlsl("${CMAKE_CURRENT_SOURCE_DIR}/source/graphic/3d/shaders/polygon_3d.hlsl" VSLight vs_5_0 g_Polygon3DLightVS "${SHADER_GEN_DIR}/polygon_3d_light_vs.h")
compile_hlsl("${CMAKE_CURRENT_SOURCE_DIR}/source/graphic/3d/shaders/polygon_3d.hlsl" VSLightTex vs_5_0 g_Polygon3DTexVS "${SHADER_GEN_DIR}/polygon_3d_tex_vs.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl" PS3D ps_5_0 g_Polygon3DTexPS "${SHADER_GEN_DIR}/polygon_3d_tex_ps.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl" PS3D_1 ps_5_0 g_Polygon3DTexPS1 "${SHADER_GEN_DIR}/polygon_3d_tex_ps_1.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl" PS3D_2 ps_5_0 g_Polygon3DTexPS2 "${SHADER_GEN_DIR}/polygon_3d_tex_ps_2.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl" PS3D_3 ps_5_0 g_Polygon3DTexPS3 "${SHADER_GEN_DIR}/polygon_3d_tex_ps_3.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl" PS3D_4 ps_5_0 g_Polygon3DTexPS4 "${SHADER_GEN_DIR}/polygon_3d_tex_ps_4.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl" PS3D_5 ps_5_0 g_Polygon3DTexPS5 "${SHADER_GEN_DIR}/polygon_3d_tex_ps_5.h")
compile_hlsl("${SHADER_DIR}/polygon.hlsl" PS3D_6 ps_5_0 g_Polygon3DTexPS6 "${SHADER_GEN_DIR}/polygon_3d_tex_ps_6.h")

compile_hlsl("${SHADER_DIR}/present.hlsl"   VSMain vs_5_0 g_PresentVS   "${SHADER_GEN_DIR}/present_vs.h")
compile_hlsl("${SHADER_DIR}/present.hlsl"   PSMain ps_5_0 g_PresentPS   "${SHADER_GEN_DIR}/present_ps.h")

add_custom_target(CompileShaders DEPENDS
    "${SHADER_GEN_DIR}/present_vs.h"   "${SHADER_GEN_DIR}/present_ps.h"
    "${SHADER_GEN_DIR}/primitive_vs.h" "${SHADER_GEN_DIR}/primitive_ps.h" "${SHADER_GEN_DIR}/primitive_ps_1.h" "${SHADER_GEN_DIR}/primitive_ps_2.h" "${SHADER_GEN_DIR}/primitive_ps_3.h" "${SHADER_GEN_DIR}/primitive_ps_4.h" "${SHADER_GEN_DIR}/primitive_ps_5.h" "${SHADER_GEN_DIR}/primitive_ps_6.h"
    "${SHADER_GEN_DIR}/image_vs.h"     "${SHADER_GEN_DIR}/image_ps.h" "${SHADER_GEN_DIR}/image_ps_1.h" "${SHADER_GEN_DIR}/image_ps_2.h" "${SHADER_GEN_DIR}/image_ps_3.h" "${SHADER_GEN_DIR}/image_ps_4.h" "${SHADER_GEN_DIR}/image_ps_5.h" "${SHADER_GEN_DIR}/image_ps_6.h"
    "${SHADER_GEN_DIR}/image_simple_ps.h"
    "${SHADER_GEN_DIR}/filter_vs.h"    "${SHADER_GEN_DIR}/filter_ps.h"
    "${SHADER_GEN_DIR}/filter_gauss4_ps.h" "${SHADER_GEN_DIR}/filter_gauss8_ps.h"
    "${SHADER_GEN_DIR}/filter_gauss16_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_0_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_1_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_2_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_3_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_4_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_5_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_6_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_7_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_8_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_9_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_10_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_11_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_12_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_13_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_14_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_15_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_16_ps.h"
    "${SHADER_GEN_DIR}/filter_blend_34_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_0_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_4_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_5_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_6_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_7_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_8_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_10_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_12_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_13_ps.h"
    "${SHADER_GEN_DIR}/filter_simple_21_ps.h"
    "${SHADER_GEN_DIR}/mask_vs.h"      "${SHADER_GEN_DIR}/mask_ps.h"
    "${SHADER_GEN_DIR}/polygon_vs.h"   "${SHADER_GEN_DIR}/polygon_ps.h" "${SHADER_GEN_DIR}/polygon_ps_1.h" "${SHADER_GEN_DIR}/polygon_ps_2.h" "${SHADER_GEN_DIR}/polygon_ps_3.h" "${SHADER_GEN_DIR}/polygon_ps_4.h" "${SHADER_GEN_DIR}/polygon_ps_5.h" "${SHADER_GEN_DIR}/polygon_ps_6.h" "${SHADER_GEN_DIR}/polygon_3d_vs.h" "${SHADER_GEN_DIR}/polygon_3d_light_vs.h" "${SHADER_GEN_DIR}/polygon_3d_tex_vs.h" "${SHADER_GEN_DIR}/polygon_3d_tex_ps.h" "${SHADER_GEN_DIR}/polygon_3d_tex_ps_1.h" "${SHADER_GEN_DIR}/polygon_3d_tex_ps_2.h" "${SHADER_GEN_DIR}/polygon_3d_tex_ps_3.h" "${SHADER_GEN_DIR}/polygon_3d_tex_ps_4.h" "${SHADER_GEN_DIR}/polygon_3d_tex_ps_5.h" "${SHADER_GEN_DIR}/polygon_3d_tex_ps_6.h"
)

# インクルード
add_library(DX12Library STATIC

    "source/system/system.cpp"
    "source/system/random.cpp"
    "source/system/clock.cpp"
    "source/system/ini.cpp"
    "source/system/math/math.cpp"
    "source/system/charcode/charcode.cpp"
    "source/system/charcode/charcode_table.cpp"
    "source/system/log/log.cpp"
    "source/system/handle/handle.cpp"
    "source/system/handle/async_load.cpp"
    "source/system/handle/async_loader.cpp"

    "source/window/window.cpp"
    "source/window/input/input.cpp"
    "source/window/input/input_glfw.cpp"
    "source/window/input/input_joypad.cpp"
    "source/window/input/input_joypad_axis_win.cpp"
    "source/window/input/input_key_handle.cpp"
    "source/window/input/input_key_handle_edit.cpp"
    "source/window/input/input_string.cpp"
    "source/window/input/input_string_win.cpp"

    "source/graphic/graphic.cpp"
    "source/graphic/primitive/primitive.cpp"
    "source/graphic/primitive/primitive_aa.cpp"
    "source/graphic/primitive/primitive_zbuffer.cpp"
    "source/graphic/primitive/primitive_init.cpp"
    "source/graphic/image/image_load.cpp"
    "source/graphic/image/image_reload.cpp"
    "source/graphic/image/image_draw.cpp"
    "source/graphic/image/image_zbuffer.cpp"
    "source/graphic/image/image_init.cpp"
    "source/graphic/image/image_polygon.cpp"
    "source/graphic/filter/filter.cpp"
    "source/graphic/filter/filter_init.cpp"
    "source/graphic/text/text_init.cpp"
    "source/graphic/text/text_font_create.cpp"
    "source/graphic/text/text_font_list.cpp"
    "source/graphic/text/text_font_substitute.cpp"
    "source/graphic/text/text_info.cpp"
    "source/graphic/text/text_draw.cpp"
    "source/graphic/text/text_draw_transform.cpp"
    "source/graphic/draw_setting/draw_setting.cpp"
    "source/graphic/draw_setting/draw_setting_shader.cpp"
    "source/graphic/3d/3d.cpp"
    "source/graphic/3d/polygon/polygon.cpp"
    "source/graphic/3d/polygon/polygon_init.cpp"
    "source/graphic/3d/polygon/polygon_draw.cpp"
    "source/graphic/3d/polygon/polygon_shader.cpp"
    "source/graphic/3d/polygon/vertex_buffer.cpp"
    "source/graphic/3d/camera/camera.cpp"
    "source/graphic/3d/light/light.cpp"
    "source/graphic/screen/screen.cpp"
    "source/graphic/screen/screen_base.cpp"
    "source/graphic/screen/screen_present.cpp"
    "source/graphic/mask/mask.cpp"
    "source/graphic/mask/mask_draw.cpp"
    
    "source/sound/sound.cpp"
    "source/sound/mem/mem_handle.cpp"
    "source/sound/mem/mem_load.cpp"
    "source/sound/mem/mem_play.cpp"
    "source/sound/mem/mem_param.cpp"
    "source/sound/mem/mem_position.cpp"
    "source/sound/mem/mem_loop.cpp"
    "source/sound/stream/stream.cpp"
    "source/sound/3d/3d.cpp"
    "source/sound/beep/beep.cpp"
    "source/sound/music/music.cpp"
    "source/sound/music/music_handle.cpp"
    "source/sound/music/music_midi_mci.cpp"
    "source/sound/music/music_midi_dm.cpp"
    "source/sound/music/music_midi_win.cpp"
    "source/sound/music/music_midi_tsf.cpp"
    "source/sound/file/file.cpp"
    "source/sound/file/file_tag.cpp"
    "source/sound/file/file_vorbis.cpp")
add_dependencies(DX12Library CompileShaders)

if(WIN32)
    target_link_libraries(DX12Library PRIVATE winmm ole32)
endif()

target_include_directories(DX12Library PUBLIC "source")
# CMake でビルドするときは、dx12lib.h の #pragma comment を使わない( リンクは CMake が行う )
target_compile_definitions(DX12Library PUBLIC DX12LIB_NO_AUTOLINK)
target_include_directories(DX12Library PRIVATE "${SHADER_GEN_DIR}")
target_include_directories(DX12Library PRIVATE "${stb_SOURCE_DIR}" "${SHADER_GEN_DIR}")
target_link_libraries(DX12Library PRIVATE glfw d3d12 dxgi miniaudio spine-cpp)

add_executable(DX12LibTest "source/main.cpp")
find_package(Threads REQUIRED)
target_link_libraries(DX12LibTest PRIVATE DX12Library Threads::Threads)

# 文字描画の確認用( main.cpp から、文字の確認だけを分けたもの )
add_executable(DX12LibTest2 "source/main2.cpp")
target_link_libraries(DX12LibTest2 PRIVATE DX12Library Threads::Threads)

# 文字描画の確認用の続き( main2.cpp が重くなったので、後半を分けたもの )
add_executable(DX12LibTest3 "source/main3.cpp")
target_link_libraries(DX12LibTest3 PRIVATE DX12Library Threads::Threads)

# サウンドの確認用( 音量・パン・周波数・再生位置・ループ・自動削除 )
add_executable(DX12LibTest4 "source/main4.cpp")
target_link_libraries(DX12LibTest4 PRIVATE DX12Library Threads::Threads)

# ウィンドウの確認用
add_executable(DX12LibTest6 "source/main6.cpp")
target_link_libraries(DX12LibTest6 PRIVATE DX12Library Threads::Threads)

# ブレンドモードの確認用( NOBLEND、ALPHA、ADD、SUB、MUL、DESTCOLOR )
add_executable(DX12LibTest100 "source/main100.cpp")
target_link_libraries(DX12LibTest100 PRIVATE DX12Library Threads::Threads)

# 垂直同期とFPSの確認用( WaitVSync、GetWaitVSyncFlag、GetFPS )
add_executable(DX12LibTest101 "source/main101.cpp")
target_link_libraries(DX12LibTest101 PRIVATE DX12Library Threads::Threads)
# main101.cpp は image_internal.h を include する( image_vs.h などの、シェーダーから作ったヘッダーが要る )
target_include_directories(DX12LibTest101 PRIVATE "${SHADER_GEN_DIR}")

# 大きいウインドウの位置と大きさの診断( SetGraphMode 1920x1080 のあと )
add_executable(DX12LibTest102 "source/main102.cpp")
target_link_libraries(DX12LibTest102 PRIVATE DX12Library Threads::Threads)

# 算術演算の確認と、MMultD の SSE2 版との速さの比較( Release でビルドする )
add_executable(DX12LibTest103 "source/main103.cpp")
target_link_libraries(DX12LibTest103 PRIVATE DX12Library Threads::Threads)

# 3D のカメラと変換行列の確認( 本家の式との全ビット比較 )
add_executable(DX12LibTest104 "source/main104.cpp")
target_link_libraries(DX12LibTest104 PRIVATE DX12Library Threads::Threads d3dcompiler)


