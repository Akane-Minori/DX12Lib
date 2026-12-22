#pragma once
// Visual Studio のプロジェクトから使うときは、必要な .lib をここで指定する
#if defined(_MSC_VER) && !defined(DX12LIB_NO_AUTOLINK)
#ifdef _DEBUG
#pragma comment(lib, "DX12Library_d.lib")
#pragma comment(lib, "glfw3_d.lib")
#pragma comment(lib, "miniaudio_d.lib")
#pragma comment(lib, "miniaudio_channel_combiner_node_d.lib")
#pragma comment(lib, "miniaudio_channel_separator_node_d.lib")
#pragma comment(lib, "miniaudio_ltrim_node_d.lib")
#pragma comment(lib, "miniaudio_reverb_node_d.lib")
#pragma comment(lib, "miniaudio_vocoder_node_d.lib")
#else
#pragma comment(lib, "DX12Library.lib")
#pragma comment(lib, "glfw3.lib")
#pragma comment(lib, "miniaudio.lib")
#pragma comment(lib, "miniaudio_channel_combiner_node.lib")
#pragma comment(lib, "miniaudio_channel_separator_node.lib")
#pragma comment(lib, "miniaudio_ltrim_node.lib")
#pragma comment(lib, "miniaudio_reverb_node.lib")
#pragma comment(lib, "miniaudio_vocoder_node.lib")
#endif
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "ole32.lib")
#endif

#include "system/system.h"

#include "graphic/graphic.h"

#include "window/window.h"

#include "sound/sound.h"

// DxLib:: 名前空間（本家と同じ。中身は dxlib_namespace.h）
#include "dxlib_namespace.h"

